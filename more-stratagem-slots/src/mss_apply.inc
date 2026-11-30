/* ---- settings in force ------------------------------------------------------------------------------------------- */

/* Sets the globals from g_own and the host's row. Slots, page_lock and page_added, the host's too, change only outside
 * a mission and its loading, so the pages play a mission with what they started it with. The rest change at any time.
 * The count goes above 4 only if the loadout screen's code is known, and its hooks go in the first time it does. */
static void installLoadoutHooks(HfMod* mod);
static int g_ticking; /* gameTick is registered */
static int g_codeChecked; /* gameLoaded checked the game's code */
static volatile LONG g_inGame; /* a mission or its loading, set by gameTick */

static int isInGame(void)
{
    uint32_t state = hf->game_state(self);
    return state == HF_STATE_MISSION || state == HF_STATE_PREPARE_MISSION;
}

static void applySettings(int start)
{
    const Settings* s = &g_own;
    g_keyPrev = s->keyPrev;
    g_keyNext = s->keyNext;
    g_wheelInvert = s->wheelInvert;
    g_foldSet = s->collapse;
    g_foldRows = s->collapseRows;
    g_foldAnimate = s->collapseAnimate;
    if (s->wheel != g_wheelOn)
    {
        g_wheelOn = s->wheel;
        if (g_wheelOn && g_hooked && g_ticking) startWheel(); /* off keeps the thread, gameTick stops taking the wheel */
    }
    if (!start && s->pageRearm != g_pageRearm)
        LOG_ONCE(kLogSettings, "page_rearm %s", s->pageRearm ? "on" : "off");
    g_pageRearm = s->pageRearm;
    if (!start && isInGame()) return; /* the rest waits for the mission to end, every sync asks again */

    uint32_t slots = g_hostOn ? g_hostSlots : s->slots;
    if (slots > kGameSlots && g_codeChecked && !g_loadoutCode)
    {
        LOG_ONCE(kLogSettings, "slots = %u, but the loadout screen's code is not the one this mod knows: 4 slots", slots);
        slots = kGameSlots;
    }
    if (slots != g_slots)
    {
        if (!start)
            LOG_ONCE(kLogSettings, "slots: %u -> %u (%s); open loadout cards follow", g_slots, slots,
                     g_hostOn ? "the host's" : "this machine's");
        g_slots = slots;
        g_extra = slots - kGameSlots;
    }
    if (g_extra != 0 && g_hooked && !g_loadoutHooked && g_loadoutCode) installLoadoutHooks(self);

    int lock = g_hostOn ? g_hostLock : s->page_lock;
    if (!start && (lock != g_pageLock || s->page_added != g_pageAdded))
        LOG_ONCE(kLogSettings, "page_lock %s, page_added %s", lock ? "on" : "off", s->page_added ? "on" : "off");
    g_pageLock = lock;
    g_pageAdded = s->page_added;
}

/* The count control is hidden while joined, since the host's count is everyone's, and locked during a mission. */
static int countHidden(void) { return g_role == HF_SESSION_JOINER; }
static int countLocked(void) { return countHidden() || g_hostOn || isInGame(); }

/* The count control's change is saved and in force at once, and every open card follows. 1 if it changed. */
static void menuPublish(void);
static uint32_t ownSlots(void) { return g_own.slots; }
static int setCount(uint32_t slots)
{
    if (countLocked() || slots < kGameSlots || slots > kMaxSlots || slots == g_own.slots) return 0;
    g_own.slots = slots;
    writeSettings();
    applySettings(0);
    menuPublish();
    LOG_ONCE(kLogSettings, "count control: slots = %u (saved)", g_own.slots);
    return 1;
}

/* Runs every game update. Takes the menu's Apply at once and syncs the host's settings every kSyncEveryMs. */
static int menuTake(Settings* out);
static void menuPublish(void);
static void menuKeyTick(void);
static void settingsTick(void)
{
    static ULONGLONG synced;
    InterlockedExchange(&g_inGame, isInGame());
    menuKeyTick();
    Settings asked;
    int apply = menuTake(&asked);
    if (apply)
    {
        clampSettings(&asked);
        asked.unused = 0;
        g_own = asked;
        int saved = writeSettings();
        LOG_ONCE(kLogSettings, "settings menu: applied%s; slots = %u, collapse %s (%u rows), page keys 0x%02X / 0x%02X, "
                 "page_wheel %s%s, page_lock %s, page_added %s, page_rearm %s", saved ? " and saved" : " (not saved)",
                 g_own.slots, g_own.collapse ? "on" : "off", g_own.collapseRows, g_own.keyPrev, g_own.keyNext,
                 g_own.wheel ? "on" : "off", g_own.wheelInvert ? " (inverted)" : "", g_own.page_lock ? "on" : "off",
                 g_own.page_added ? "on" : "off", g_own.pageRearm ? "on" : "off");
    }
    ULONGLONG ms = GetTickCount64();
    if (!apply && ms - synced < kSyncEveryMs) return;
    synced = ms;
    syncHost();
    applySettings(0);
    menuPublish();
}

