// ---- every game update --------------------------------------------------------------------------
#include "mss_mi_update.hpp"

#include "mss_game.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_state.hpp"

using globals::handMoved;
using globals::pager;
using globals::refitting;

namespace hand
{

// Every update, the in-hand record is kept on the row its entry is in, an entry in hand that is out
// of the list is put in it, and a held entry that is done (not in hand any more, landed and called
// in) leaves the list again.
void follow(ULONGLONG ms)
{
    Hand hand;
    int inHand = read(&hand); // also learns the local player's id, for ballEndedHook
    if (handMoved.pending)
    {
        // logs whether the game kept the row this mod wrote in the record an update ago
        handMoved.pending = 0;
        if (!inHand)
            LOG_ONCE(
                logs::kHand,
                "in hand: an update after type %u's record was pointed at row %u, no record is "
                "there",
                handMoved.type,
                handMoved.row + 1);
        else
            LOG_ONCE(
                logs::kHand,
                "in hand: an update after type %u's record was pointed at row %u, it names type %u, row %u"
                "; its twin row %d%s",
                handMoved.type,
                handMoved.row + 1,
                hand.type,
                hand.row + 1,
                hand.twin != nullptr ? static_cast<int>(game::get32(hand.twin + kTwinRow)) + 1 : 0,
                hand.type == handMoved.type && hand.row == handMoved.row ? " (kept)"
                                                                         : " (NOT kept)");
    }
    uint8_t* list = following() ? pages::localList() : nullptr;
    uint32_t n = list != nullptr ? game::get32(list + game::kLoadoutCount) : 0;
    if (list == nullptr || n > game::kGameListMax)
        return;

    // The record names a row that holds another entry. Not acted on at once: when the stratagem
    // list opens, the record shows for one update with the type and row of the last stratagem
    // thrown, before the game clears it or the next code fills it (seen in game, 0.2.0: that
    // stratagem was put in the list of the page shown, for nothing).
    static uint32_t oddType;
    static uint32_t oddRow;
    static ULONGLONG oddSince;
    int odd = inHand && !(hand.row < n && pages::entryType(list, hand.row) == hand.type);
    if (!odd)
        oddSince = 0;
    else if (oddSince == 0 || oddType != hand.type || oddRow != hand.row)
    {
        oddType = hand.type;
        oddRow = hand.row;
        oddSince = ms;
    }
    if (odd && ms - oddSince >= kHandSettleMs)
    {
        // Still so, so the list changed between the code and the hand, or in a way this mod did not
        // make. The record moves to its type's entry, which is put in the list first if it is out.
        // the list is not written again every update for an entry that finds no row
        static ULONGLONG tried;
        static uint32_t saidType;
        static uint32_t saidRow;
        uint32_t i = 0;
        while (i < n && pages::entryType(list, i) != hand.type)
            i++;
        if (i == n && ms - tried >= 250)
            for (uint32_t k = 0; k < pager.items; k++)
                if (!pager.gone[k] && game::get32(pager.state[k]) == hand.type && !pager.shown[k])
                {
                    tried = ms;
                    refitting = 1;
                    if (bring(k, "a stratagem in hand"))
                    {
                        n = game::get32(list + game::kLoadoutCount);
                        for (i = 0; i < n && pages::entryType(list, i) != hand.type; i++)
                        {
                        }
                    }
                    refitting = 0;
                    break;
                }
        if (i < n)
            move(hand.type, hand.row, i, n, "its row held another entry");
        else if (saidType != hand.type || saidRow != hand.row)
        {
            saidType = hand.type;
            saidRow = hand.row;
            LOG_ONCE(
                logs::kHand,
                "in hand: type %u's record names row %u, which holds type %u, and the type is not in the "
                "list",
                hand.type,
                hand.row + 1,
                hand.row < n ? pages::entryType(list, hand.row) : 0);
        }
    }

    uint64_t now = game::clockNow();
    int done = 0;
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.held[k] || pager.gone[k])
            continue;
        uint32_t type = game::get32(pager.state[k]);
        uint32_t i = 0;
        if (inHand && hand.type == type)
        {
            pager.heldUntil[k] = ms + kHeldGraceMs;
            continue;
        }
        while (i < n && pages::entryType(list, i) != type)
            i++;
        if (i < n && pages::callingIn(list + game::kLoadoutSlots + i * game::kLoadoutSlot, now))
            continue;
        if (ms >= pager.heldUntil[k])
            done = 1;
    }
    if (done)
    {
        refitting = 1;
        pages::switchTo(pager.page, "a held stratagem is done", 0);
        refitting = 0;
    }
}

} // namespace hand

namespace pages
{

// 1 while the list is still the mission's, which is when one of the game's entries it went to the
// mission with (Reinforce, Resupply...) is in it. When the mission ends the game puts the profile's
// loadout, picks only, in the same list, some seconds before it resets it and while the game's
// state is still the mission's. Those picks are the pages' own types, so without this check the
// update takes the list for a page too full and cuts it down to one.
int missionList(const uint8_t* list)
{
    uint32_t n = game::get32(list + game::kLoadoutCount);
    if (pager.fixed == 0)
        return 1;
    for (uint32_t i = 0; i < n && i < game::kGameListMax; i++)
        for (uint32_t j = 0; j < pager.fixed; j++)
            if (entryType(list, i) == pager.fixedTypes[j])
                return 1;
    return 0;
}

} // namespace pages
