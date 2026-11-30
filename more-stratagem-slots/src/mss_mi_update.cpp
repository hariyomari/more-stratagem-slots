/* ---- every game update ------------------------------------------------------------------------------------------- */
#include "mss_mi_update.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_hand.hpp"

namespace mss
{

/* Every update, the in-hand record is kept on the row its entry is in, an entry in hand that is out of the list is put
 * in it, and a held entry that is done (not in hand any more, landed and called in) leaves the list again. */
void followHand(ULONGLONG ms)
{
    Hand hand;
    int inHand = handOf(&hand); /* also learns the local player's id, for ballEndedHook */
    if (g_handMoved.pending)
    {
        /* logs whether the game kept the row this mod wrote in the record an update ago */
        g_handMoved.pending = 0;
        if (!inHand) LOG_ONCE(kLogHand, "in hand: an update after type %u's record was pointed at row %u, no record is "
                               "there", g_handMoved.type, g_handMoved.row + 1);
        else
            LOG_ONCE(kLogHand, "in hand: an update after type %u's record was pointed at row %u, it names type %u, row %u"
                     "; its twin row %d%s", g_handMoved.type, g_handMoved.row + 1, hand.type, hand.row + 1,
                     hand.twin != nullptr ? static_cast<int>(get32(hand.twin + kTwinRow)) + 1 : 0,
                     hand.type == g_handMoved.type && hand.row == g_handMoved.row ? " (kept)" : " (NOT kept)");
    }
    uint8_t* list = following() ? localList() : nullptr;
    uint32_t n = list != nullptr ? get32(list + kLoadoutCount) : 0;
    if (list == nullptr || n > kGameListMax) return;

    /* The record names a row that holds another entry. Not acted on at once: when the stratagem list opens, the record
     * shows for one update with the type and row of the last stratagem thrown, before the game clears it or the next
     * code fills it (seen in game, 0.2.0: that stratagem was put in the list of the page shown, for nothing). */
    static uint32_t oddType, oddRow;
    static ULONGLONG oddSince;
    int odd = inHand && !(hand.row < n && entryType(list, hand.row) == hand.type);
    if (!odd) oddSince = 0;
    else if (oddSince == 0 || oddType != hand.type || oddRow != hand.row)
    {
        oddType = hand.type;
        oddRow = hand.row;
        oddSince = ms;
    }
    if (odd && ms - oddSince >= kHandSettleMs)
    {
        /* Still so, so the list changed between the code and the hand, or in a way this mod did not make. The record
         * moves to its type's entry, which is put in the list first if it is out. */
        static ULONGLONG tried; /* the list is not written again every update for an entry that finds no row */
        static uint32_t saidType, saidRow;
        uint32_t i = 0;
        while (i < n && entryType(list, i) != hand.type) i++;
        if (i == n && ms - tried >= 250)
            for (uint32_t k = 0; k < g_pager.items; k++)
                if (!g_pager.gone[k] && get32(g_pager.state[k]) == hand.type && !g_pager.shown[k])
                {
                    tried = ms;
                    g_refitting = 1;
                    if (bring(k, "a stratagem in hand"))
                    {
                        n = get32(list + kLoadoutCount);
                        for (i = 0; i < n && entryType(list, i) != hand.type; i++) {}
                    }
                    g_refitting = 0;
                    break;
                }
        if (i < n) handMove(hand.type, hand.row, i, n, "its row held another entry");
        else if (saidType != hand.type || saidRow != hand.row)
        {
            saidType = hand.type;
            saidRow = hand.row;
            LOG_ONCE(kLogHand, "in hand: type %u's record names row %u, which holds type %u, and the type is not in the "
                     "list", hand.type, hand.row + 1, hand.row < n ? entryType(list, hand.row) : 0);
        }
    }

    uint64_t now = clockNow();
    int done = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.held[k] || g_pager.gone[k]) continue;
        uint32_t type = get32(g_pager.state[k]), i = 0;
        if (inHand && hand.type == type)
        {
            g_pager.heldUntil[k] = ms + kHeldGraceMs;
            continue;
        }
        while (i < n && entryType(list, i) != type) i++;
        if (i < n && callingIn(list + kLoadoutSlots + i * kLoadoutSlot, now)) continue;
        if (ms >= g_pager.heldUntil[k]) done = 1;
    }
    if (done)
    {
        g_refitting = 1;
        switchPage(g_pager.page, "a held stratagem is done", 0);
        g_refitting = 0;
    }
}

/* 1 while the list is still the mission's, which is when one of the game's entries it went to the mission with
 * (Reinforce, Resupply...) is in it. When the mission ends the game puts the profile's loadout, picks only, in the
 * same list, some seconds before it resets it and while the game's state is still the mission's. Those picks are the
 * pages' own types, so without this check the update takes the list for a page too full and cuts it down to one. */
int missionList(const uint8_t* list)
{
    uint32_t n = get32(list + kLoadoutCount);
    if (g_pager.fixed == 0) return 1;
    for (uint32_t i = 0; i < n && i < kGameListMax; i++)
        for (uint32_t j = 0; j < g_pager.fixed; j++)
            if (entryType(list, i) == g_pager.fixedTypes[j]) return 1;
    return 0;
}

} // namespace mss
