// ---- Eagles -------------------------------------------------------------------------------------
#include "mss_mi_eagles.hpp"

#include "mss_game.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_rearm.hpp"
#include "mss_state.hpp"

using globals::activatingLocal;
using globals::eaglesOk;
using globals::pager;
using globals::pageRearm;

namespace
{

// The game keeps its Eagles together only within the list: a cooldown starting on one Eagle (or on
// Eagle Rearm) is given to the other Eagles there, and the rearm refills their uses. Eagles on
// another page get the same here, and they count when the game asks whether any Eagle still has
// uses left (it starts the rearm by itself when none has) or whether any is below its full uses.

int isEagle(uint32_t type)
{
    const uint8_t* info = game::stratagemInfo(type);
    return info != nullptr && game::get32(info + game::kInfoLinked) == game::kTypeEagleRearm;
}

int onPage(uint32_t k)
{
    return k < pages::kMaxItems && pager.shown[k];
}

// After the game started a cooldown on the local list's entry `slot`.
void mirrorEagles(uint32_t slot)
{
    const uint8_t* list = eaglesOk ? pages::localList() : nullptr;
    if (list == nullptr || slot >= game::get32(list + game::kLoadoutCount) ||
        slot >= game::kGameListMax)
        return;
    const uint8_t* from = list + game::kLoadoutSlots + slot * game::kLoadoutSlot;
    uint32_t type = game::get32(from);
    int rearm = type == game::kTypeEagleRearm;
    if (!rearm && !isEagle(type))
        return;
    uint64_t now = game::clockNow();
    uint64_t end = game::get64(from + game::kEntryCooldownEnd);
    uint32_t followed = 0;
    for (uint32_t k = 0; k < pager.items; k++)
    {
        uint32_t t = game::get32(pager.state[k]);
        if (pager.gone[k] || onPage(k) || t == type || !isEagle(t))
            continue;
        game::put64(pager.state[k] + game::kEntryCooldownEnd, end);
        game::put64(pager.state[k] + game::kEntryStart, now);
        if (rearm)
            game::put32(pager.state[k] + game::kEntryUses,
                        game::get32(pager.fresh[k] + game::kEntryUses));
        followed++;
    }
    if (followed == 0)
        return;
    LOG_ONCE(logs::kEagle,
             "%s (type %u, row %u): %u Eagle(s) on other pages follow, cooldown ends in %d ms",
             rearm ? "Eagle Rearm" : "Eagle",
             type,
             slot + 1,
             followed,
             static_cast<int>((static_cast<int64_t>(end) - static_cast<int64_t>(now)) / 1000));
    if (!rearm)
        return;
    // the game refills the list's Eagles with uses it computes; the other pages' get their uses at
    // ready-up
    uint32_t n = game::get32(list + game::kLoadoutCount);
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t t = pages::entryType(list, i);
        if (!isEagle(t))
            continue;
        for (uint32_t k = 0; k < pager.items; k++)
            if (game::get32(pager.fresh[k]) == t)
                LOG_ONCE(logs::kEagle,
                         "Eagle Rearm: type %u in the list has %u uses, %u at ready-up",
                         t,
                         game::get32(list + game::kLoadoutSlots + i * game::kLoadoutSlot +
                                     game::kEntryUses),
                         game::get32(pager.fresh[k] + game::kEntryUses));
    }
}

// An Eagle on another page has uses left, or with `belowFull` has fewer than its full uses.
int eagleLeft(int belowFull)
{
    for (uint32_t k = 0; k < pager.items && eaglesOk; k++)
    {
        if (pager.gone[k] || onPage(k) || !isEagle(game::get32(pager.state[k])))
            continue;
        uint32_t uses = game::get32(pager.state[k] + game::kEntryUses);
        if (belowFull ? uses < game::get32(pager.fresh[k] + game::kEntryUses) : uses != 0)
            return 1;
    }
    return 0;
}

} // namespace

namespace eagles
{

void cooldownHook(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t setStart, float seconds)
{
    original::cooldown(history, peer, slot, setStart, seconds);
    if (!eaglesOk || !pager.active || peer != game::localPeer())
        return;
    const uint8_t* list = pages::localList();
    if (list != nullptr && slot < game::get32(list + game::kLoadoutCount) &&
        slot < game::kGameListMax)
    {
        const uint8_t* e = list + game::kLoadoutSlots + slot * game::kLoadoutSlot;
        LOG_ONCE(logs::kHand,
                 "used: type %u in row %u (page %u), its call-in ends in %d ms",
                 game::get32(e),
                 slot + 1,
                 pager.page + 1,
                 static_cast<int>((static_cast<int64_t>(game::get64(e + game::kEntryCallEnd)) -
                                   static_cast<int64_t>(game::clockNow())) /
                                  1000));
    }
    mirrorEagles(slot);
    rearm::markSpent(slot);
}

void cooldownSystemsHook(uint64_t peer, uint32_t slot, uint8_t setStart, float seconds)
{
    original::cooldownSystems(peer, slot, setStart, seconds);
    if (pager.active && peer == game::localPeer())
        mirrorEagles(slot);
}

// Asked by the local player's activation (its call that starts the rearm by itself), or by effects.
// Only the first is answered for the pages: the player's u32 id is not mapped here (the game's own
// mapping reads out of bounds for an id it doesn't know).
uint8_t eaglesSpentHook(uint8_t* unused, uint32_t player)
{
    uint8_t spent = original::eaglesSpent(unused, player);
    if (spent && pager.active && activatingLocal && eagleLeft(0))
    {
        LOG_ONCE(
            logs::kEagle,
            "the list's Eagles are spent, but not those on other pages: no rearm by itself yet");
        return 0;
    }
    return spent;
}

uint8_t eaglesUsedHook(uint8_t* unused, uint8_t* list)
{
    uint8_t used = original::eaglesUsed(unused, list);
    if (used || !pager.active || list == nullptr || list != pages::localList() || !eagleLeft(1))
        return used;
    // The game asks this to show Eagle Rearm. It shows on every page, or with page_rearm = off only
    // on the pages that hold an Eagle, as in a list of the game's own.
    if (pageRearm)
        return 1;
    uint32_t n = game::get32(list + game::kLoadoutCount);
    for (uint32_t i = 0; i < n && i < game::kGameListMax; i++)
        if (isEagle(pages::entryType(list, i)))
            return 1;
    return 0;
}

} // namespace eagles
