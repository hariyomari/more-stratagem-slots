static int g_hook_tried; /* InstallHooks ran (once) */
static int g_hooked;     /* the main hooks are in: Tick does its work */
static void InstallHooks(HfMod* mod);
static void SettingsTick(void); /* see "settings in force" */


/* The page keys and the wheel, while the list is open. Until then, waits for the game to reach the ship, where the
 * hooks go in (see InstallHooks). */
static void Tick(HfMod* mod, float dt, void* user)
{
    (void)mod; (void)dt; (void)user;
    SettingsTick(); /* the menu's Apply and the host's settings, hooks or not */
    if (!g_hooked)
    {
        uint32_t state = hf->game_state(self);
        if (!g_hook_tried && state != HF_STATE_NONE && state != HF_STATE_SPLASH && state != HF_STATE_TITLE)
            InstallHooks(self);
        return;
    }
    static int was_prev, was_next;
    int prev = (GetAsyncKeyState((int)g_key_prev) & 0x8000) != 0, next = (GetAsyncKeyState((int)g_key_next) & 0x8000) != 0;
    int press_prev = prev && !was_prev, press_next = next && !was_next;
    was_prev = prev;
    was_next = next;
    ULONGLONG ms = GetTickCount64();
    /* What other mods (or the mission) added to the list since the last update: counted, taken into the pages, and if
     * the list is then fuller than a page allows, the page is put in again so the rows left free are free again (the
     * next addition needs them). With page_lock = on, held back like any page change while a stratagem is coming in. */
    int mission = hf->game_state(self) == HF_STATE_MISSION;
    InterlockedExchange(&g_in_mission, mission);
    /* a list that is not the mission's (any more, or yet) is left as it is: no refit, no page change */
    static int was_ours = 1;
    const uint8_t* ours_list = g_pager.active && mission ? LocalList() : NULL;
    int ours = ours_list != NULL && MissionList(ours_list);
    if (ours_list != NULL && ours != was_ours)
    {
        was_ours = ours;
        if (ours) LOG_ONCE(LOG_PAGE, "pages: the list is the mission's again");
        else
            LOG_ONCE(LOG_PAGE, "pages: none of the game's %u entries from ready-up are in the list (%u entries; the "
                     "mission is over?): the list is left as it is", g_pager.fixed, Get32(ours_list + LOADOUT_COUNT));
    }
    if (g_pager.active && mission && ours)
    {
        const uint8_t* now = LocalList();
        uint32_t n = now != NULL ? Get32(now + LOADOUT_COUNT) : 0;
        if (now != NULL && !g_pager.checked && n >= g_pager.in_record && n <= GAME_LIST_MAX)
        {
            /* the record the pages were set up from must be this player's: its picks are in this player's list */
            uint8_t taken[GAME_LIST_MAX] = { 0 };
            uint32_t seen = 0;
            for (uint32_t k = 0; k < g_pager.in_record; k++)
            {
                uint32_t type = Get32(g_pager.state[k]), i = 0;
                while (i < n && (taken[i] || EntryType(now, i) != type)) i++;
                if (i < n) { taken[i] = 1; seen++; }
            }
            g_pager.checked = 1;
            if (seen < g_pager.in_record)
            {
                LOG_ONCE(LOG_PAGE, "pages: only %u of the record's %u picks are in the local list (another player's "
                         "record?): no pages this mission", seen, g_pager.in_record);
                g_pager.active = 0;
            }
        }
        if (now != NULL && g_pager.active && g_pager.checked && g_eagles_ok) RearmTick();
        if (now != NULL && g_pager.active && g_pager.checked && g_follow_ok) FollowHand(ms);
        if (now != NULL && g_pager.active && g_pager.checked && FitPages(now) > g_pager.per_page)
        {
            g_refitting = 1;
            SwitchPage(g_pager.page, "room in the list", 0);
            g_refitting = 0;
        }
        /* A parked entry the game would show now goes in the list, one it would not goes out (see "parking"): the
         * same page again, around them. Held back like any change of rows, and asked again. */
        static ULONGLONG park_tried;
        if (now != NULL && g_pager.active && g_pager.checked && ParkPending() && ms - park_tried >= PARK_EVERY_MS)
        {
            park_tried = ms;
            g_refitting = g_park_refit = 1;
            SwitchPage(g_pager.page, "a parked stratagem", 0);
            g_refitting = g_park_refit = 0;
        }
        /* a page another mod asked for (mss_set_page): as a page key would, held back the same way */
        LONG asked = InterlockedExchange(&g_page_request, -1);
        if (asked >= 0 && now != NULL && g_pager.active && g_pager.checked && (uint32_t)asked < g_pager.pages &&
            (uint32_t)asked != g_pager.page && SwitchPage((uint32_t)asked, "another mod", 0) > 0)
            play_sound(0, SOUND_MOVE);
    }
    else
        InterlockedExchange(&g_page_request, -1); /* no pages now: an old request does not wait for the next mission */
    int live = g_pager.active && (!mission || ours) && g_pager.pages >= 2 && g_list_is_open &&
               (!g_label_ok || ms - (ULONGLONG)g_list_seen < WHEEL_LIVE_MS) && GameFocused();
    /* page_wheel off (after the thread started): the hook takes no wheel, and steps from before are dropped */
    InterlockedExchange64(&g_wheel_until, live && g_wheel_on ? (LONG64)(ms + WHEEL_LIVE_MS) : 0);
    LONG wheel = InterlockedExchange(&g_wheel_steps, 0);
    if (!g_wheel_on) wheel = 0;
    if (!live) return;
    int step = press_next ? 1 : press_prev ? -1 : wheel > 0 ? 1 : wheel < 0 ? -1 : 0; /* a step per update */
    if (step == 0) return;
    if (!press_next && !press_prev && (wheel > 1 || wheel < -1))
        InterlockedExchangeAdd(&g_wheel_steps, wheel - step); /* the rest for the next updates */
    const char* why = press_next ? "next key" : press_prev ? "previous key" :
                      (step > 0) != (g_wheel_invert != 0) ? "wheel up" : "wheel down";
    uint32_t to = step > 0 ? (g_pager.page + 1) % g_pager.pages : (g_pager.page + g_pager.pages - 1) % g_pager.pages;
    if (SwitchPage(to, why, 0) > 0) play_sound(0, SOUND_MOVE);
    else InterlockedExchange(&g_wheel_steps, 0); /* held back: drop the rest of the wheel's steps */
}

