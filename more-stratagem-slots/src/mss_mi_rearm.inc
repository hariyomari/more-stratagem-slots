/* ---- uses that rearm --------------------------------------------------------------------------------------------- */

/* HellForge 0.5's "rearms after uses" (a stats option, its docs/modding/stats-mods.md): a ticked stratagem's uses go
 * with no cooldown between them, the cooldown starts once they are spent, and when it ends they come back. HellForge
 * hooks the cooldown start too (this mod's detour runs first and calls its): spent, it notes the list row, and its
 * update refills that row after the cooldown, but only while the row holds the same type; a row seen with another
 * type is forgotten. A page change puts other entries in the rows, so a stratagem spent on one page would stay at 0
 * uses. The same is done here by entry instead of by row: an entry of this mod's (a pick, or a parked entry) that is
 * spent when its cooldown starts is marked, and the update gives it its uses at ready-up back once the cooldown has
 * ended, in the list on whatever row or out of it. A row that kept its entry is refilled by HellForge (its update
 * runs before the mods'), and the mark just goes. The game's own entries that stay on every page are not kept here:
 * their refill is HellForge's alone.
 * Only RVA_COOLDOWN marks: every use starts its cooldown there (research/page-change-findings.md) and it is the one
 * HellForge hooks; RVA_COOLDOWN_SYSTEMS sets a cooldown without a use.
 * The tick is HellForge's StratagemRearm table (SDK 20's hellforge_components.h: a u32 by stratagem type, 1 ticked),
 * read with get_live when the cooldown starts, since it can change while the game runs. An older HellForge has no
 * such table and is not asked, and a type HellForge refuses the tick on (Eagles, Eagle Rearm, team cooldowns, mods'
 * stratagems) has no row: not ticked, and nothing here runs. */
#define REARM_SDK 20u            /* the first SDK whose loader has the table (an older one logs every read of it) */
static int RearmsAfterUses(uint32_t type)
{
    /* HF_FIELD(StratagemRearm, rearms) spelled out: SDK 16's hellforge_components.h has no HfStratagemRearm */
    static const HfField rearms = { "StratagemRearm", 25480438u, 0, 4, HF_TYPE_U32, __LINE__ };
    HfLiveValue live;
    if (hf->version < REARM_SDK) return 0;
    return hf->get_live(self, type, &rearms, &live) != 0 && (uint32_t)live.now.number == 1u;
}

/* Where this mod's entries in the list are now, as a page change finds them (by type, in order): each item's row and
 * each parked entry's, or -1. */
static void FindEntries(const uint8_t* list, uint32_t n, int* found, int* park_row)
{
    uint8_t taken[GAME_LIST_MAX] = { 0 };
    for (uint32_t k = 0; k < MAX_ITEMS; k++) found[k] = -1;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || EntryType(list, i) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        found[k] = (int)i;
    }
    FindParks(list, n, taken, park_row);
}

/* After the game started a cooldown on the local list's entry `slot`: spent and ticked, it is marked. */
static void RearmMark(uint32_t slot)
{
    const uint8_t* list = LocalList();
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    if (list == NULL || n > GAME_LIST_MAX || slot >= n) return;
    const uint8_t* e = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
    uint32_t type = Get32(e);
    if (Get32(e + ENTRY_USES) != 0 || !RearmsAfterUses(type)) return;
    int found[MAX_ITEMS], park_row[GAME_LIST_MAX];
    FindEntries(list, n, found, park_row);
    uint8_t* mark = NULL;
    const uint8_t* fresh = NULL;
    for (uint32_t k = 0; k < g_pager.items; k++)
        if (found[k] == (int)slot) { mark = &g_pager.rearm[k]; fresh = g_pager.fresh[k]; }
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (park_row[c] == (int)slot) { mark = &g_pager.park_rearm[c]; fresh = g_pager.park_fresh[c]; }
    if (mark == NULL)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u in row %u is spent and rearms after uses, but its entry is the game's own "
                 "(not a pick or a parked entry): its refill is left to HellForge", type, slot + 1);
        return;
    }
    uint32_t full = Get32(fresh + ENTRY_USES);
    if (*mark || full == 0) return; /* marked by an earlier call for the same use, or nothing to give back */
    *mark = 1;
    LOG_ONCE(LOG_REARM, "rearm: type %u in row %u (page %u shown) is spent and rearms after uses: marked, its %u uses "
             "come back when its cooldown ends, in %d ms, wherever it is then", type, slot + 1, g_pager.page + 1, full,
             (int)(((int64_t)Get64(e + ENTRY_COOLDOWN_END) - (int64_t)Now()) / 1000));
}

/* One marked entry at `now` (NULL: used up, it left the list), with its row (or -1) and its page (0: a parked entry)
 * for the log: 1 once done with, 0 while its cooldown runs. */
static int RearmDone(uint8_t* entry, const uint8_t* fresh, int row, uint32_t page, uint64_t now)
{
    uint32_t type = Get32(fresh), full = Get32(fresh + ENTRY_USES);
    if (entry == NULL)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u was used up and left the list before its cooldown ended: not refilled",
                 type);
        return 1;
    }
    uint32_t left = Get32(entry + ENTRY_USES);
    if (left == 0 && now < Get64(entry + ENTRY_COOLDOWN_END)) return 0;
    char where[48];
    if (row >= 0) wsprintfA(where, page != 0 ? "in row %d" : "a parked entry in row %d", row + 1);
    else if (page != 0) wsprintfA(where, "out of the list, on page %u", page);
    else lstrcpyA(where, "parked, out of the list");
    if (left != 0)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u (%s) has %u uses again, not from this mod (HellForge refills a row that "
                 "kept its entry)", type, where, left);
        return 1;
    }
    Put32(entry + ENTRY_USES, full);
    LOG_ONCE(LOG_REARM, "rearm: type %u (%s) refilled now that its cooldown has ended: %u uses", type, where, full);
    return 1;
}

/* Every update: the marked entries whose cooldown has ended get their uses at ready-up back, wherever they are. */
static void RearmTick(void)
{
    if (memchr(g_pager.rearm, 1, sizeof g_pager.rearm) == NULL &&
        memchr(g_pager.park_rearm, 1, sizeof g_pager.park_rearm) == NULL) return;
    uint8_t* list = LocalList();
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    uint64_t now = Now();
    if (list == NULL || n > GAME_LIST_MAX || now == 0) return;
    int found[MAX_ITEMS], park_row[GAME_LIST_MAX];
    FindEntries(list, n, found, park_row);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.rearm[k]) continue;
        uint8_t* entry = found[k] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)found[k] * LOADOUT_SLOT : g_pager.state[k];
        /* used up, as a page change tells it (in a full list its row was written over: its state here is its entry) */
        if (g_pager.gone[k] || (g_pager.shown[k] && found[k] < 0 && n < GAME_LIST_MAX)) entry = NULL;
        if (RearmDone(entry, g_pager.fresh[k], found[k], g_pager.per_page != 0 ? k / g_pager.per_page + 1 : 1, now))
            g_pager.rearm[k] = 0;
    }
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        if (!g_pager.park_rearm[c]) continue;
        uint8_t* entry = park_row[c] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)park_row[c] * LOADOUT_SLOT :
                         g_pager.park_state[c];
        if (g_pager.park_gone[c] || ParkUsedUp(c, park_row, n)) entry = NULL;
        if (RearmDone(entry, g_pager.park_fresh[c], park_row[c], 0, now)) g_pager.park_rearm[c] = 0;
    }
}

