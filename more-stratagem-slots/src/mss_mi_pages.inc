/* ---- pages ------------------------------------------------------------------------------------------------------- */

/* The in-mission list never holds more than 16: the game's own entries (mission stratagems, linked ones like Eagle
 * Rearm, whatever it adds during the mission) stay in it, and the picks take turns in it a page at a time (slots 1..k,
 * then k+1..2k, ...; k = 16 - the game's entries at ready-up). A pick's uses and cooldown live in its own entry, so a
 * pick out of the list keeps them here (its cooldown is an end time: it runs on). The page changes with the keys while
 * the list is open. A stratagem in hand stays in the list through a change (see "the stratagem in hand"); only when it
 * finds no row there does the page change by itself, to the one that holds it. */
#define MAX_ITEMS (MAX_SLOTS + GAME_LIST_MAX)
typedef struct
{
    int active;                   /* a loadout's picks went to the mission and were found again in its record */
    int paged;                    /* its list has been in pages (more than one page, or an entry taken in) */
    uint32_t picks;               /* the loadout's picks: items 0..picks-1 */
    uint32_t items;               /* the picks, then the entries taken in during the mission (page_added) */
    uint32_t per_page, pages, page;
    uint32_t in_record;           /* the picks the record went to the mission with (page 1 at ready-up) */
    int checked;                  /* those picks were seen in the local player's list (the record was this player's) */
    uint32_t fixed_types[GAME_LIST_MAX], fixed; /* the game's entries at ready-up: on every page */
    uint8_t fresh[MAX_ITEMS][LOADOUT_SLOT]; /* each item's entry at ready-up (or when it was taken in) */
    uint8_t state[MAX_ITEMS][LOADOUT_SLOT]; /* its entry now (for the items in the list: as of the last page change) */
    uint8_t gone[MAX_ITEMS];      /* left the list during the mission (used up): not put back */
    uint8_t shown[MAX_ITEMS];     /* put in the list by the last page change (or at ready-up) */
    uint8_t held[MAX_ITEMS];      /* ... though not of the page shown: in hand, landing or still being called in (see
                                   * "the stratagem in hand") */
    uint64_t held_until[MAX_ITEMS]; /* GetTickCount64: a held item stays at least until then after it left the hand */
    uint8_t rearm[MAX_ITEMS];     /* spent, and its uses come back when its cooldown ends (see "uses that rearm") */
    /* parking: the game's entries taken out of the record at ready-up, each in the list only while it can be used */
    uint32_t parks;
    uint8_t park_fresh[GAME_LIST_MAX][LOADOUT_SLOT]; /* its entry at ready-up */
    uint8_t park_state[GAME_LIST_MAX][LOADOUT_SLOT]; /* its entry now (in the list: as of the last change) */
    uint8_t park_in[GAME_LIST_MAX];   /* put in the list by the last change */
    uint8_t park_gone[GAME_LIST_MAX]; /* left the list during the mission (used up) */
    uint8_t park_rearm[GAME_LIST_MAX]; /* spent, and its uses come back when its cooldown ends, as a pick's do */
    volatile uint8_t park_want[GAME_LIST_MAX]; /* the game would show it now (ParkAsk, in the HUD list's update) */
} Pager;
static Pager g_pager;
static int g_list_is_open;
static int g_refitting;           /* the page change under way is the update's own (room in the list), not the player's */
static int g_park_refit;          /* ... and only for the parked entries: the page stays as it is */
static volatile LONG g_in_mission; /* Tick saw the mission's state */

static uint32_t EntryType(const uint8_t* list, uint32_t i) { return Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT); }

/* The local player's id, as PlayerHistory entries hold it at +0 (0: none). */
static uint64_t LocalPeer(void)
{
    const uint8_t* network = *(const uint8_t* const*)(game + RVA_G_NETWORK);
    return network != NULL ? Get64(network + NETWORK_LOCAL_PEER) : 0;
}

/* The local player's in-mission list (the record layout), or NULL. */
static uint8_t* LocalList(void)
{
    uint8_t* history = *(uint8_t* const*)(game + RVA_G_HISTORY);
    uint64_t peer = LocalPeer();
    if (history == NULL || peer == 0) return NULL;
    uint32_t n = Get32(history + HISTORY_COUNT);
    for (uint32_t i = 0; i < n && i < HISTORY_MAX; i++)
    {
        uint8_t* entry = history + (size_t)i * HISTORY_STRIDE;
        if (Get64(entry) == peer) return entry + HISTORY_LIST;
    }
    return NULL;
}

static uint32_t PageFirst(uint32_t page) { return page * g_pager.per_page; }
static uint32_t PageEnd(uint32_t page)
{
    uint32_t end = (page + 1) * g_pager.per_page;
    return end < g_pager.items ? end : g_pager.items;
}

/* A stratagem a player can put in a loadout: a stable id, and the flag the loadout's own refresh shows a type by. The
 * mission's own (Reinforce, Resupply, Eagle Rearm, objective stratagems) are not. */
#define INFO_STABLE 4u
static int Selectable(uint32_t type)
{
    const uint8_t* info = Info(type);
    return info != NULL && Get32(info + INFO_STABLE) != 0 && (Get32(info + INFO_FLAGS) & 2) != 0;
}

