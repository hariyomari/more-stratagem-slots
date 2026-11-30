/* ---- Eagles ------------------------------------------------------------------------------------------------------ */

/* The game keeps its Eagles together only within the list: a cooldown starting on one Eagle (or on Eagle Rearm) is
 * given to the other Eagles there, and the rearm refills their uses. Eagles on another page get the same here, and
 * they count when the game asks whether any Eagle still has uses left (it starts the rearm by itself when none has) or
 * whether any is below its full uses. */

static int IsEagle(uint32_t type)
{
    const uint8_t* info = Info(type);
    return info != NULL && Get32(info + INFO_LINKED) == TYPE_EAGLE_REARM;
}

static int OnPage(uint32_t k) { return k < MAX_ITEMS && g_pager.shown[k]; }

/* After the game started a cooldown on the local list's entry `slot`. */
static void MirrorEagles(uint32_t slot)
{
    const uint8_t* list = g_eagles_ok ? LocalList() : NULL;
    if (list == NULL || slot >= Get32(list + LOADOUT_COUNT) || slot >= GAME_LIST_MAX) return;
    const uint8_t* from = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
    uint32_t type = Get32(from);
    int rearm = type == TYPE_EAGLE_REARM;
    if (!rearm && !IsEagle(type)) return;
    uint64_t now = Now(), end = Get64(from + ENTRY_COOLDOWN_END);
    uint32_t followed = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        uint32_t t = Get32(g_pager.state[k]);
        if (g_pager.gone[k] || OnPage(k) || t == type || !IsEagle(t)) continue;
        Put64(g_pager.state[k] + ENTRY_COOLDOWN_END, end);
        Put64(g_pager.state[k] + ENTRY_START, now);
        if (rearm) Put32(g_pager.state[k] + ENTRY_USES, Get32(g_pager.fresh[k] + ENTRY_USES));
        followed++;
    }
    if (followed == 0) return;
    LOG_ONCE(LOG_EAGLE, "%s (type %u, row %u): %u Eagle(s) on other pages follow, cooldown ends in %d ms",
             rearm ? "Eagle Rearm" : "Eagle", type, slot + 1, followed, (int)(((int64_t)end - (int64_t)now) / 1000));
    if (!rearm) return;
    /* the game refills the list's Eagles with uses it computes; the other pages' get their uses at ready-up */
    uint32_t n = Get32(list + LOADOUT_COUNT);
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t t = EntryType(list, i);
        if (!IsEagle(t)) continue;
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (Get32(g_pager.fresh[k]) == t)
                LOG_ONCE(LOG_EAGLE, "Eagle Rearm: type %u in the list has %u uses, %u at ready-up", t,
                         Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT + ENTRY_USES),
                         Get32(g_pager.fresh[k] + ENTRY_USES));
    }
}

static void Cooldown(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t set_start, float seconds)
{
    g_cooldown(history, peer, slot, set_start, seconds);
    if (!g_eagles_ok || !g_pager.active || peer != LocalPeer()) return;
    const uint8_t* list = LocalList();
    if (list != NULL && slot < Get32(list + LOADOUT_COUNT) && slot < GAME_LIST_MAX)
    {
        const uint8_t* e = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
        LOG_ONCE(LOG_HAND, "used: type %u in row %u (page %u), its call-in ends in %d ms", Get32(e), slot + 1,
                 g_pager.page + 1, (int)(((int64_t)Get64(e + ENTRY_CALL_END) - (int64_t)Now()) / 1000));
    }
    MirrorEagles(slot);
    RearmMark(slot);
}

static void CooldownSystems(uint64_t peer, uint32_t slot, uint8_t set_start, float seconds)
{
    g_cooldown_systems(peer, slot, set_start, seconds);
    if (g_pager.active && peer == LocalPeer()) MirrorEagles(slot);
}

/* An Eagle on another page has uses left, or with `below_full` has fewer than its full uses. */
static int EagleLeft(int below_full)
{
    for (uint32_t k = 0; k < g_pager.items && g_eagles_ok; k++)
    {
        if (g_pager.gone[k] || OnPage(k) || !IsEagle(Get32(g_pager.state[k]))) continue;
        uint32_t uses = Get32(g_pager.state[k] + ENTRY_USES);
        if (below_full ? uses < Get32(g_pager.fresh[k] + ENTRY_USES) : uses != 0) return 1;
    }
    return 0;
}

/* Asked by the local player's activation (its call that starts the rearm by itself), or by effects. Only the first is
 * answered for the pages: the player's u32 id is not mapped here (the game's own mapping reads out of bounds for an id
 * it doesn't know). */
static uint8_t EaglesSpent(uint8_t* unused, uint32_t player)
{
    uint8_t spent = g_eagles_spent(unused, player);
    if (spent && g_pager.active && g_activating_local && EagleLeft(0))
    {
        LOG_ONCE(LOG_EAGLE, "the list's Eagles are spent, but not those on other pages: no rearm by itself yet");
        return 0;
    }
    return spent;
}

static uint8_t EaglesUsed(uint8_t* unused, uint8_t* list)
{
    uint8_t used = g_eagles_used(unused, list);
    if (used || !g_pager.active || list == NULL || list != LocalList() || !EagleLeft(1)) return used;
    /* The game asks this to show Eagle Rearm. It shows on every page, or with page_rearm = off only on the pages that
     * hold an Eagle, as in a list of the game's own. */
    if (g_page_rearm) return 1;
    uint32_t n = Get32(list + LOADOUT_COUNT);
    for (uint32_t i = 0; i < n && i < GAME_LIST_MAX; i++)
        if (IsEagle(EntryType(list, i))) return 1;
    return 0;
}

