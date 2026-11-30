/* ---- Eagles ------------------------------------------------------------------------------------------------------ */
#include "mss_mi_eagles.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_rearm.hpp"

namespace mss
{

/* The game keeps its Eagles together only within the list: a cooldown starting on one Eagle (or on Eagle Rearm) is
 * given to the other Eagles there, and the rearm refills their uses. Eagles on another page get the same here, and
 * they count when the game asks whether any Eagle still has uses left (it starts the rearm by itself when none has) or
 * whether any is below its full uses. */

static int isEagle(uint32_t type)
{
    const uint8_t* info = stratagemInfo(type);
    return info != nullptr && get32(info + kInfoLinked) == kTypeEagleRearm;
}

static int onPage(uint32_t k) { return k < kMaxItems && g_pager.shown[k]; }

/* After the game started a cooldown on the local list's entry `slot`. */
static void mirrorEagles(uint32_t slot)
{
    const uint8_t* list = g_eaglesOk ? localList() : nullptr;
    if (list == nullptr || slot >= get32(list + kLoadoutCount) || slot >= kGameListMax) return;
    const uint8_t* from = list + kLoadoutSlots + slot * kLoadoutSlot;
    uint32_t type = get32(from);
    int rearm = type == kTypeEagleRearm;
    if (!rearm && !isEagle(type)) return;
    uint64_t now = clockNow(), end = get64(from + kEntryCooldownEnd);
    uint32_t followed = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        uint32_t t = get32(g_pager.state[k]);
        if (g_pager.gone[k] || onPage(k) || t == type || !isEagle(t)) continue;
        put64(g_pager.state[k] + kEntryCooldownEnd, end);
        put64(g_pager.state[k] + kEntryStart, now);
        if (rearm) put32(g_pager.state[k] + kEntryUses, get32(g_pager.fresh[k] + kEntryUses));
        followed++;
    }
    if (followed == 0) return;
    LOG_ONCE(kLogEagle, "%s (type %u, row %u): %u Eagle(s) on other pages follow, cooldown ends in %d ms",
             rearm ? "Eagle Rearm" : "Eagle", type, slot + 1, followed,
             static_cast<int>((static_cast<int64_t>(end) - static_cast<int64_t>(now)) / 1000));
    if (!rearm) return;
    /* the game refills the list's Eagles with uses it computes; the other pages' get their uses at ready-up */
    uint32_t n = get32(list + kLoadoutCount);
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t t = entryType(list, i);
        if (!isEagle(t)) continue;
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (get32(g_pager.fresh[k]) == t)
                LOG_ONCE(kLogEagle, "Eagle Rearm: type %u in the list has %u uses, %u at ready-up", t,
                         get32(list + kLoadoutSlots + i * kLoadoutSlot + kEntryUses),
                         get32(g_pager.fresh[k] + kEntryUses));
    }
}

void cooldownHook(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t setStart, float seconds)
{
    g_cooldown(history, peer, slot, setStart, seconds);
    if (!g_eaglesOk || !g_pager.active || peer != localPeer()) return;
    const uint8_t* list = localList();
    if (list != nullptr && slot < get32(list + kLoadoutCount) && slot < kGameListMax)
    {
        const uint8_t* e = list + kLoadoutSlots + slot * kLoadoutSlot;
        LOG_ONCE(kLogHand, "used: type %u in row %u (page %u), its call-in ends in %d ms", get32(e), slot + 1,
                 g_pager.page + 1,
                 static_cast<int>((static_cast<int64_t>(get64(e + kEntryCallEnd)) -
                                   static_cast<int64_t>(clockNow())) / 1000));
    }
    mirrorEagles(slot);
    rearmMark(slot);
}

void cooldownSystemsHook(uint64_t peer, uint32_t slot, uint8_t setStart, float seconds)
{
    g_cooldownSystems(peer, slot, setStart, seconds);
    if (g_pager.active && peer == localPeer()) mirrorEagles(slot);
}

/* An Eagle on another page has uses left, or with `belowFull` has fewer than its full uses. */
static int eagleLeft(int belowFull)
{
    for (uint32_t k = 0; k < g_pager.items && g_eaglesOk; k++)
    {
        if (g_pager.gone[k] || onPage(k) || !isEagle(get32(g_pager.state[k]))) continue;
        uint32_t uses = get32(g_pager.state[k] + kEntryUses);
        if (belowFull ? uses < get32(g_pager.fresh[k] + kEntryUses) : uses != 0) return 1;
    }
    return 0;
}

/* Asked by the local player's activation (its call that starts the rearm by itself), or by effects. Only the first is
 * answered for the pages: the player's u32 id is not mapped here (the game's own mapping reads out of bounds for an id
 * it doesn't know). */
uint8_t eaglesSpentHook(uint8_t* unused, uint32_t player)
{
    uint8_t spent = g_eaglesSpent(unused, player);
    if (spent && g_pager.active && g_activatingLocal && eagleLeft(0))
    {
        LOG_ONCE(kLogEagle, "the list's Eagles are spent, but not those on other pages: no rearm by itself yet");
        return 0;
    }
    return spent;
}

uint8_t eaglesUsedHook(uint8_t* unused, uint8_t* list)
{
    uint8_t used = g_eaglesUsed(unused, list);
    if (used || !g_pager.active || list == nullptr || list != localList() || !eagleLeft(1)) return used;
    /* The game asks this to show Eagle Rearm. It shows on every page, or with page_rearm = off only on the pages that
     * hold an Eagle, as in a list of the game's own. */
    if (g_pageRearm) return 1;
    uint32_t n = get32(list + kLoadoutCount);
    for (uint32_t i = 0; i < n && i < kGameListMax; i++)
        if (isEagle(entryType(list, i))) return 1;
    return 0;
}

} // namespace mss
