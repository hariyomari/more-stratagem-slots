/* ---- pages ------------------------------------------------------------------------------------------------------- */

/* The in-mission list never holds more than 16: the game's own entries (mission stratagems, linked ones like Eagle
 * Rearm, whatever it adds during the mission) stay in it, and the picks take turns in it a page at a time. A pick's
 * uses and cooldown live in its own entry, so a pick out of the list keeps them here (its cooldown is an end time: it
 * runs on). A stratagem in hand stays in the list through a page change (see "the stratagem in hand"). */
constexpr auto kMaxItems = kMaxSlots + kGameListMax;
typedef struct
{
    int active;     /* a loadout's picks went to the mission and were found again in its record */
    int paged;      /* its list has been in pages (more than one page, or an entry taken in) */
    uint32_t picks; /* items 0..picks-1 */
    uint32_t items; /* the picks, then the entries taken in during the mission (page_added) */
    uint32_t perPage, pages, page;
    uint32_t inRecord; /* the picks the record went to the mission with (page 1 at ready-up) */
    int checked;       /* those picks were seen in the local player's list (the record was this player's) */
    uint32_t fixedTypes[kGameListMax], fixed; /* the game's entries at ready-up, on every page */
    uint8_t fresh[kMaxItems][kLoadoutSlot]; /* each item's entry at ready-up (or when it was taken in) */
    uint8_t state[kMaxItems][kLoadoutSlot]; /* its entry now, or as of the last page change while it is in the list */
    uint8_t gone[kMaxItems];  /* used up during the mission, not put back */
    uint8_t shown[kMaxItems]; /* put in the list by the last page change (or at ready-up) */
    uint8_t held[kMaxItems];  /* ... though not on the page shown (see "the stratagem in hand") */
    uint64_t heldUntil[kMaxItems]; /* GetTickCount64, a held item stays at least until then after it left the hand */
    uint8_t rearm[kMaxItems]; /* spent, and its uses come back when its cooldown ends (see "uses that rearm") */
    /* parking: the game's entries taken out of the record at ready-up, each in the list only while it can be used */
    uint32_t parks;
    uint8_t parkFresh[kGameListMax][kLoadoutSlot]; /* its entry at ready-up */
    uint8_t parkState[kGameListMax][kLoadoutSlot]; /* its entry now (in the list: as of the last change) */
    uint8_t parkIn[kGameListMax];   /* put in the list by the last change */
    uint8_t parkGone[kGameListMax]; /* used up during the mission */
    uint8_t parkRearm[kGameListMax]; /* as rearm, for a parked entry */
    volatile uint8_t parkWant[kGameListMax]; /* the game would show it now (parkAsk, in the HUD list's update) */
} Pager;
static Pager g_pager;
static int g_listIsOpen;
static int g_refitting; /* the page change under way is the update's own, not the player's */
static int g_parkRefit; /* ... and only for the parked entries: the page stays as it is */
static volatile LONG g_inMission; /* gameTick saw the mission's state */

static uint32_t entryType(const uint8_t* list, uint32_t i) { return get32(list + kLoadoutSlots + i * kLoadoutSlot); }

/* The local player's id, as PlayerHistory entries hold it at +0 (0: none). */
static uint64_t localPeer(void)
{
    const uint8_t* network = *(const uint8_t* const*)(game + kRvaGNetwork);
    return network != NULL ? get64(network + kNetworkLocalPeer) : 0;
}

/* The local player's in-mission list (the record layout), or NULL. */
static uint8_t* localList(void)
{
    uint8_t* history = *(uint8_t* const*)(game + kRvaGHistory);
    uint64_t peer = localPeer();
    if (history == NULL || peer == 0) return NULL;
    uint32_t n = get32(history + kHistoryCount);
    for (uint32_t i = 0; i < n && i < kHistoryMax; i++)
    {
        uint8_t* entry = history + (size_t)i * kHistoryStride;
        if (get64(entry) == peer) return entry + kHistoryList;
    }
    return NULL;
}

static uint32_t pageFirst(uint32_t page) { return page * g_pager.perPage; }
static uint32_t pageEnd(uint32_t page)
{
    uint32_t end = (page + 1) * g_pager.perPage;
    return end < g_pager.items ? end : g_pager.items;
}

/* A stratagem a player can put in a loadout: a stable id, and the flag the loadout's own refresh shows a type by. The
 * mission's own (Reinforce, Resupply, Eagle Rearm, objective stratagems) are not. */
constexpr uint32_t kInfoStable = 4u;
static int selectable(uint32_t type)
{
    const uint8_t* info = stratagemInfo(type);
    return info != NULL && get32(info + kInfoStable) != 0 && (get32(info + kInfoFlags) & 2) != 0;
}

