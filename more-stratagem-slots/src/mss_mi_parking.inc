/* ---- parking ------------------------------------------------------------------------------------------------------ */

/* A mission with many objectives (HellForge's level 11 is two missions in one) starts with all its objectives'
 * stratagems in the list: 11 of the game's own entries, and so 5 rows for the picks. The game shows and takes such an
 * entry only where it can be used (RVA_AVAILABLE: in its objective's area, mostly), and never adds or removes it. So,
 * from PARK_FROM entries of the game's on, those are parked: taken out of the record at ready-up and kept here with
 * their state, like a pick on another page. The HUD list's update asks the game about each (ParkAsk); one that can be
 * used goes back in the list, after the page's picks (so no pick's row moves), and out again when it can't. They take
 * the rows a page leaves free first (LIST_SPARE); a page gets smaller only when more of them are in at once.
 *
 * Never parked: what a loadout can hold (a level's own stratagem, like level 11's FRV), and the entries the game finds
 * by type by itself or that the player expects on every page: */
static int Parkable(uint32_t type)
{
    switch (type)
    {
    case 124u: /* Reinforce */
    case 123u: /* (its other kind: 0x66A1440 knows both) */
    case 145u: /* SOS Beacon */
    case 33u:  /* Resupply */
    case 128u: /* Upload Discovery */
    case 49u:  /* Eagle Rearm: the game starts it by itself when the Eagles are spent */
        return 0;
    }
    return Info(type) != NULL && !Selectable(type);
}

/* The parked entries that are in the list: each one's row (or -1), by type among the rows not taken, which it takes.
 * Returns how many. */
static uint32_t FindParks(const uint8_t* list, uint32_t n, uint8_t* taken, int* row)
{
    uint32_t in = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        row[c] = -1;
        if (g_pager.park_gone[c]) continue;
        uint32_t type = Get32(g_pager.park_state[c]), i = 0;
        while (i < n && (taken[i] || Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        row[c] = (int)i;
        in++;
    }
    return in;
}

/* A parked entry that was put in the list and is not there any more was used up, as a pick is. Not when the list was
 * full: then an entry appended since has its row (the game's appends write over row 16), and it is still this mod's to
 * put back, as it was at the last change. */
static int ParkUsedUp(uint32_t c, const int* row, uint32_t n)
{
    return g_pager.park_in[c] && row[c] < 0 && n < GAME_LIST_MAX;
}

/* A parked entry is not where the game would have it now (in the list or out of it). */
static int ParkPending(void)
{
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.park_gone[c] && (g_pager.park_want[c] != 0) != (g_pager.park_in[c] != 0)) return 1;
    return 0;
}

/* The list against the pages. Its entries are the items in it, the game's own from ready-up, and whatever was added
 * since (by the mission, or by another mod such as P.S.S.). With page_added, an added loadout stratagem is taken in as
 * an item after the picks, so it is in the pages like them; anything else stays on every page. A page is as many items
 * as fit beside the entries that stay, less LIST_SPARE rows left free for the next addition, so the pages are counted
 * again from the list as it is now. Returns the page's items in the list (not those held from another page, which are
 * in the rows the page leaves free). */
static uint32_t FitPages(const uint8_t* list)
{
    uint32_t n = Get32(list + LOADOUT_COUNT);
    if (n > GAME_LIST_MAX || g_pager.per_page == 0) return 0;
    uint8_t taken[GAME_LIST_MAX] = { 0 };
    uint32_t ours = 0, held = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        ours++;
        if (g_pager.held[k]) held++;
    }
    /* the parked entries in the list are neither the picks' nor entries that stay; those the game would show now
     * get rows whether they are in yet or not */
    int park_row[GAME_LIST_MAX];
    uint32_t parked_in = FindParks(list, n, taken, park_row), wanted = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.park_gone[c] && g_pager.park_want[c] && !ParkUsedUp(c, park_row, n)) wanted++;
    uint32_t fixed_types[GAME_LIST_MAX];
    memcpy(fixed_types, g_pager.fixed_types, sizeof fixed_types);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i]) continue;
        const uint8_t* e = list + LOADOUT_SLOTS + i * LOADOUT_SLOT;
        uint32_t type = Get32(e), j = 0, k = 0;
        while (j < g_pager.fixed && fixed_types[j] != type) j++;
        if (j < g_pager.fixed) { fixed_types[j] = 0xFFFFFFFFu; continue; }
        g_pager.paged = 1; /* something was added: from here on the pages leave rows free for the next */
        if (!g_page_added || !Selectable(type)) continue;
        /* an item out of the list that was added again (P.S.S. after a change of players) is that item; else a new one */
        while (k < g_pager.items && (g_pager.shown[k] || g_pager.gone[k] || Get32(g_pager.state[k]) != type)) k++;
        if (k == g_pager.items)
        {
            if (g_pager.items >= MAX_ITEMS) continue;
            g_pager.items++;
            memcpy(g_pager.fresh[k], e, LOADOUT_SLOT);
            g_pager.gone[k] = 0;
            LOG_ONCE(LOG_PAGE, "pages: type %u in row %u was added to the list: item %u, in the pages after the picks", type,
                     i + 1, k + 1);
        }
        memcpy(g_pager.state[k], e, LOADOUT_SLOT);
        g_pager.shown[k] = 1;
        taken[i] = 1;
        ours++;
        g_pager.paged = 1;
    }
    uint32_t others = n - ours - parked_in, room = GAME_LIST_MAX - others;
    /* a loadout that fits and has had nothing added keeps its one page, with whatever rows are free */
    uint32_t spare = g_pager.paged ? LIST_SPARE : 0;
    if (wanted > spare) spare = wanted; /* the parked entries shown take the free rows first, then the page's */
    uint32_t per = room > spare ? room - spare : 1;
    uint32_t pages = (g_pager.items + per - 1) / per;
    if (pages == 0) pages = 1;
    if (per != g_pager.per_page || pages != g_pager.pages)
    {
        uint32_t first = PageFirst(g_pager.page);
        LOG_ONCE(LOG_PAGE, "pages: %u entries stay on every page, %u items: %u pages of %u now (%u of %u before)", others,
                 g_pager.items, pages, per, g_pager.pages, g_pager.per_page);
        g_pager.per_page = per;
        g_pager.pages = pages;
        g_pager.page = first / per;
        if (g_pager.page >= pages) g_pager.page = pages - 1;
    }
    if (pages >= 2) g_pager.paged = 1;
    return ours - held;
}

/* A list entry's fields past type (+0) and uses (+4): u64 times on the game's clock (microseconds). */
#define ENTRY_USES 4u
#define ENTRY_START 0x10u        /* its cooldown's start */
#define ENTRY_COOLDOWN_END 0x18u
#define ENTRY_CALL_END 0x20u     /* its call-in's end (set when it is used: now + the call-in time) */
#define CALL_HOLD_US 2000000ull  /* after a call-in ends its row flashes 1.5 s ("activating") */
#define TYPE_EAGLE_REARM 49u
#define INFO_LINKED 200u         /* u32: the type it brings along (an Eagle's is Eagle Rearm) */

static uint64_t g_view_until;    /* the HUD rows are logged until then, after a page change */

/* The game's clock, or 0 (without the Eagles' code, which checks where it is read). */
static uint64_t Now(void)
{
    if (!g_eagles_ok) return 0;
    const uint8_t* clock = *(const uint8_t* const*)(game + RVA_G_CLOCK);
    return clock != NULL ? Get64(clock + 0x18) : 0;
}

/* Being called in, or its row still flashing after: its row must keep showing it. */
static int CallingIn(const uint8_t* entry, uint64_t now)
{
    uint64_t end = Get64(entry + ENTRY_CALL_END);
    return now != 0 && end != 0 && now < end + CALL_HOLD_US;
}

/* The local player's list row named by the game's in-hand records (RVA_ARMED_QUERY), or -1. */
#define ARMED_COUNT 28u
#define ARMED_RECORDS 96u
#define ARMED_STRIDE 40u
#define ARMED_HOLD_MS 10000u     /* a record that holds a page change longer than this is not waited for */
static int ArmedRow(const uint8_t** record)
{
    *record = NULL;
    if (!g_eagles_ok) return -1;
    const uint8_t* system = *(const uint8_t* const*)(game + RVA_G_ARMED);
    if (system == NULL) return -1;
    uint32_t n = Get32(system + ARMED_COUNT);
    const uint8_t* records = *(const uint8_t* const*)(system + ARMED_RECORDS);
    uint64_t peer = LocalPeer();
    if (records == NULL || peer == 0 || n > 1024) return -1;
    for (uint32_t i = 0; i < n; i++)
    {
        const uint8_t* r = records + (size_t)i * ARMED_STRIDE;
        uint32_t row = Get32(r + 24);
        if (Get64(r + 16) == peer && r[1] == 0 && row < GAME_LIST_MAX) { *record = r; return (int)row; }
    }
    return -1;
}

