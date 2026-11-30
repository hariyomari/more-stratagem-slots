/* ---- parking ------------------------------------------------------------------------------------------------------ */

/* A mission with many objectives (HellForge's level 11 is two missions in one) starts with all its objectives'
 * stratagems in the list: 11 of the game's own entries, and so 5 rows for the picks. The game shows and takes such an
 * entry only where it can be used (kRvaAvailable: in its objective's area, mostly), and never adds or removes it. So,
 * from kParkFrom entries of the game's on, those are parked: taken out of the record at ready-up and kept here with
 * their state, like a pick on another page. The HUD list's update asks the game about each (parkAsk). One that can be
 * used goes back in the list after the page's picks, so no pick's row moves, and out again when it can't.
 *
 * Never parked: what a loadout can hold (a level's own stratagem, like level 11's FRV), and the entries the game finds
 * by type by itself or that the player expects on every page: */
static int parkable(uint32_t type)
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
    return stratagemInfo(type) != NULL && !selectable(type);
}

/* Sets row[c] to each parked entry's row in the list, or -1, and marks that row taken. Returns how many are in. */
static uint32_t findParks(const uint8_t* list, uint32_t n, uint8_t* taken, int* row)
{
    uint32_t in = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        row[c] = -1;
        if (g_pager.parkGone[c]) continue;
        uint32_t type = get32(g_pager.parkState[c]), i = 0;
        while (i < n && (taken[i] || get32(list + kLoadoutSlots + i * kLoadoutSlot) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        row[c] = (int)i;
        in++;
    }
    return in;
}

/* A parked entry that was put in the list and is not there any more was used up, as a pick is. Not when the list was
 * full: then an entry appended since has its row (the game's appends write over row 16), and it is put back as it was
 * at the last change. */
static int parkUsedUp(uint32_t c, const int* row, uint32_t n)
{
    return g_pager.parkIn[c] && row[c] < 0 && n < kGameListMax;
}

/* A parked entry is not where the game would have it now (in the list or out of it). */
static int parkPending(void)
{
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.parkGone[c] && (g_pager.parkWant[c] != 0) != (g_pager.parkIn[c] != 0)) return 1;
    return 0;
}

/* Counts the pages again from the list as it is now. With page_added, a loadout stratagem added since ready-up (by the
 * mission or another mod) becomes an item after the picks. Anything else added stays on every page. A page is as many
 * items as fit beside the entries that stay, less kListSpare rows left free for the next addition. Returns the page's
 * items in the list, without those held from another page. */
static uint32_t fitPages(const uint8_t* list)
{
    uint32_t n = get32(list + kLoadoutCount);
    if (n > kGameListMax || g_pager.perPage == 0) return 0;
    uint8_t taken[kGameListMax] = { 0 };
    uint32_t ours = 0, held = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || get32(list + kLoadoutSlots + i * kLoadoutSlot) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        ours++;
        if (g_pager.held[k]) held++;
    }
    /* the parked entries the game would show now get rows whether they are in yet or not */
    int parkRow[kGameListMax];
    uint32_t parkedIn = findParks(list, n, taken, parkRow), wanted = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.parkGone[c] && g_pager.parkWant[c] && !parkUsedUp(c, parkRow, n)) wanted++;
    uint32_t fixedTypes[kGameListMax];
    memcpy(fixedTypes, g_pager.fixedTypes, sizeof fixedTypes);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i]) continue;
        const uint8_t* e = list + kLoadoutSlots + i * kLoadoutSlot;
        uint32_t type = get32(e), j = 0, k = 0;
        while (j < g_pager.fixed && fixedTypes[j] != type) j++;
        if (j < g_pager.fixed) { fixedTypes[j] = 0xFFFFFFFFu; continue; }
        g_pager.paged = 1; /* something was added, so from here on the pages leave rows free */
        if (!g_pageAdded || !selectable(type)) continue;
        /* an item out of the list and added again (P.S.S. after a change of players) is that item, else a new one */
        while (k < g_pager.items && (g_pager.shown[k] || g_pager.gone[k] || get32(g_pager.state[k]) != type)) k++;
        if (k == g_pager.items)
        {
            if (g_pager.items >= kMaxItems) continue;
            g_pager.items++;
            memcpy(g_pager.fresh[k], e, kLoadoutSlot);
            g_pager.gone[k] = 0;
            LOG_ONCE(kLogPage, "pages: type %u in row %u was added to the list: item %u, in the pages after the picks", type,
                     i + 1, k + 1);
        }
        memcpy(g_pager.state[k], e, kLoadoutSlot);
        g_pager.shown[k] = 1;
        taken[i] = 1;
        ours++;
        g_pager.paged = 1;
    }
    uint32_t others = n - ours - parkedIn, room = kGameListMax - others;
    /* a loadout that fits and has had nothing added keeps its one page, with whatever rows are free */
    uint32_t spare = g_pager.paged ? kListSpare : 0;
    if (wanted > spare) spare = wanted; /* the parked entries shown take the free rows first, then the page's */
    uint32_t per = room > spare ? room - spare : 1;
    uint32_t pages = (g_pager.items + per - 1) / per;
    if (pages == 0) pages = 1;
    if (per != g_pager.perPage || pages != g_pager.pages)
    {
        uint32_t first = pageFirst(g_pager.page);
        LOG_ONCE(kLogPage, "pages: %u entries stay on every page, %u items: %u pages of %u now (%u of %u before)", others,
                 g_pager.items, pages, per, g_pager.pages, g_pager.perPage);
        g_pager.perPage = per;
        g_pager.pages = pages;
        g_pager.page = first / per;
        if (g_pager.page >= pages) g_pager.page = pages - 1;
    }
    if (pages >= 2) g_pager.paged = 1;
    return ours - held;
}

/* A list entry's fields past type (+0) and uses (+4): u64 times on the game's clock (microseconds). */
constexpr uint32_t kEntryUses = 4u;
constexpr uint32_t kEntryStart = 0x10u; /* its cooldown's start */
constexpr uint32_t kEntryCooldownEnd = 0x18u;
constexpr uint32_t kEntryCallEnd = 0x20u;    /* its call-in's end (set when it is used: now + the call-in time) */
constexpr uint64_t kCallHoldUs = 2000000ull; /* after a call-in ends its row flashes 1.5 s ("activating") */
constexpr uint32_t kTypeEagleRearm = 49u;
constexpr uint32_t kInfoLinked = 200u; /* u32: the type it brings along (an Eagle's is Eagle Rearm) */

static uint64_t g_viewUntil; /* the HUD rows are logged until then, after a page change */

/* The game's clock, or 0 (without the Eagles' code, which checks where it is read). */
static uint64_t clockNow(void)
{
    if (!g_eaglesOk) return 0;
    const uint8_t* clock = *(const uint8_t* const*)(game + kRvaGClock);
    return clock != NULL ? get64(clock + 0x18) : 0;
}

/* Being called in, or its row still flashing after: its row must keep showing it. */
static int callingIn(const uint8_t* entry, uint64_t now)
{
    uint64_t end = get64(entry + kEntryCallEnd);
    return now != 0 && end != 0 && now < end + kCallHoldUs;
}

/* The local player's list row named by the game's in-hand records (kRvaArmedQuery), or -1. */
constexpr uint32_t kArmedCount = 28u;
constexpr uint32_t kArmedRecords = 96u;
constexpr uint32_t kArmedStride = 40u;
constexpr uint32_t kArmedHoldMs = 10000u; /* a record that holds a page change longer than this is not waited for */
static int armedRow(const uint8_t** record)
{
    *record = NULL;
    if (!g_eaglesOk) return -1;
    const uint8_t* system = *(const uint8_t* const*)(game + kRvaGArmed);
    if (system == NULL) return -1;
    uint32_t n = get32(system + kArmedCount);
    const uint8_t* records = *(const uint8_t* const*)(system + kArmedRecords);
    uint64_t peer = localPeer();
    if (records == NULL || peer == 0 || n > 1024) return -1;
    for (uint32_t i = 0; i < n; i++)
    {
        const uint8_t* r = records + (size_t)i * kArmedStride;
        uint32_t row = get32(r + 24);
        if (get64(r + 16) == peer && r[1] == 0 && row < kGameListMax) { *record = r; return (int)row; }
    }
    return -1;
}

