/* ---- settings in force ------------------------------------------------------------------------------------------- */

/* The globals from g_own and the host's row. The page keys, the wheel, page_rearm and the collapse settings at any
 * time; slots, page_lock and page_added outside a mission (and its loading) only, the host's too, so the pages play a
 * mission with what they started it with. Open loadout cards follow the count. It goes above 4 only with the loadout
 * screen's code known; its hooks go in the first time it does. */
static void InstallLoadoutHooks(HfMod* mod);
static int g_ticking;    /* Tick is registered */
static int g_code_checked; /* GameLoaded checked the game's code */
static volatile LONG g_in_game; /* a mission or its loading (Tick): slots, page_lock and page_added wait */

static int InGame(void)
{
    uint32_t state = hf->game_state(self);
    return state == HF_STATE_MISSION || state == HF_STATE_PREPARE_MISSION;
}

static void ApplySettings(int start)
{
    const Settings* s = &g_own;
    g_key_prev = s->key_prev;
    g_key_next = s->key_next;
    g_wheel_invert = s->wheel_invert;
    g_fold_set = s->collapse;
    g_fold_rows = s->collapse_rows;
    g_fold_animate = s->collapse_animate;
    if (s->wheel != g_wheel_on)
    {
        g_wheel_on = s->wheel;
        if (g_wheel_on && g_hooked && g_ticking) StartWheel(); /* off: Tick stops taking the wheel (the thread stays) */
    }
    if (!start && s->page_rearm != g_page_rearm)
        LOG_ONCE(LOG_SETTINGS, "page_rearm %s", s->page_rearm ? "on" : "off");
    g_page_rearm = s->page_rearm;
    if (!start && InGame()) return; /* the rest after the mission (asked again at every sync) */

    uint32_t slots = g_host_on ? g_host_slots : s->slots;
    if (slots > GAME_SLOTS && g_code_checked && !g_loadout_code)
    {
        LOG_ONCE(LOG_SETTINGS, "slots = %u, but the loadout screen's code is not the one this mod knows: 4 slots", slots);
        slots = GAME_SLOTS;
    }
    if (slots != g_slots)
    {
        if (!start)
            LOG_ONCE(LOG_SETTINGS, "slots: %u -> %u (%s); open loadout cards follow", g_slots, slots,
                     g_host_on ? "the host's" : "this machine's");
        g_slots = slots;
        g_extra = slots - GAME_SLOTS;
    }
    if (g_extra != 0 && g_hooked && !g_loadout_hooked && g_loadout_code) InstallLoadoutHooks(self);

    int lock = g_host_on ? g_host_lock : s->page_lock;
    if (!start && (lock != g_page_lock || s->page_added != g_page_added))
        LOG_ONCE(LOG_SETTINGS, "page_lock %s, page_added %s", lock ? "on" : "off", s->page_added ? "on" : "off");
    g_page_lock = lock;
    g_page_added = s->page_added;
}

/* The count control's: not there while joined (the host's count is everyone's), and off during a mission. */
static int CountHidden(void) { return g_role == HF_SESSION_JOINER; }
static int CountLocked(void) { return CountHidden() || g_host_on || InGame(); }

/* The count control: the player's own slots set, saved and in force at once (every open card follows). 1 if it
 * changed. */
static void MenuPublish(void);
static uint32_t OwnSlots(void) { return g_own.slots; }
static int SetCount(uint32_t slots)
{
    if (CountLocked() || slots < GAME_SLOTS || slots > MAX_SLOTS || slots == g_own.slots) return 0;
    g_own.slots = slots;
    WriteSettings();
    ApplySettings(0);
    MenuPublish();
    LOG_ONCE(LOG_SETTINGS, "count control: slots = %u (saved)", g_own.slots);
    return 1;
}

/* Every game update: the menu's Apply (saved, then in force), and the
 * host's settings and those in force every SYNC_EVERY_MS. */
static int MenuTake(Settings* out);
static void MenuPublish(void);
static void MenuKeyTick(void);
static void SettingsTick(void)
{
    static ULONGLONG synced;
    InterlockedExchange(&g_in_game, InGame());
    MenuKeyTick();
    Settings asked;
    int apply = MenuTake(&asked);
    if (apply)
    {
        ClampSettings(&asked);
        asked.unused = 0;
        g_own = asked;
        int saved = WriteSettings();
        LOG_ONCE(LOG_SETTINGS, "settings menu: applied%s; slots = %u, collapse %s (%u rows), page keys 0x%02X / 0x%02X, "
                 "page_wheel %s%s, page_lock %s, page_added %s, page_rearm %s", saved ? " and saved" : " (not saved)",
                 g_own.slots, g_own.collapse ? "on" : "off", g_own.collapse_rows, g_own.key_prev, g_own.key_next,
                 g_own.wheel ? "on" : "off", g_own.wheel_invert ? " (inverted)" : "", g_own.page_lock ? "on" : "off",
                 g_own.page_added ? "on" : "off", g_own.page_rearm ? "on" : "off");
    }
    ULONGLONG ms = GetTickCount64();
    if (!apply && ms - synced < SYNC_EVERY_MS) return;
    synced = ms;
    SyncHost();
    ApplySettings(0);
    MenuPublish();
}

