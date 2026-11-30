/* ---- the stratagem in hand --------------------------------------------------------------------------------------- */
#include "mss_mi_hand.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"

namespace mss
{

/* What the game ties to a list row past the frame it reads it in (research/page-change-findings.md):
 *   in hand: the in-hand record names the row (kRvaHandSet). The HUD shows that row as the one in hand and the input
 *     keeps it from being taken again, whatever entry is in it;
 *   thrown: the ball carries {type, row} to its activation (kRvaActivate) or to its end without one (kRvaBallEnded);
 *   called in: nothing. The uses, the cooldown and the call-in's end are in the entry and move with it, and the HUD
 *     row works out "being called in" from its entry every frame. It only holds that state for 1.5 s after the
 *     call-in's end (row + kRowFlash), whatever entry it shows then.
 * So with page_lock off a page change needs no holding back. The entry in hand stays in the list in a row the page
 * leaves free (it is "held") and the record is pointed at that row. The ball's row is pointed at its type's entry when
 * the game uses it, and the rows whose entry changed lose their flash. A held entry leaves the list again once it has
 * landed and been called in. With page_lock on none of this runs and a change waits. */

constexpr uint32_t kArmedPeer = 16u;
constexpr uint32_t kArmedRow = 24u;
constexpr uint32_t kArmedTwins = 80u;
constexpr uint32_t kTwinStride = 76u;
constexpr uint32_t kTwinPlayer = 8u;
constexpr uint32_t kFlashLiveMs = 300u;  /* how long the HUD lists' updates clear the flash of the rows that changed */

/* The local player's in-hand record: 1 when a stratagem is in hand. */
int handOf(Hand* hand)
{
    memset(hand, 0, sizeof *hand);
    if (!g_followOk) return 0;
    uint8_t* system = *reinterpret_cast<uint8_t* const*>(game + kRvaGArmed);
    if (system == nullptr) return 0;
    uint32_t n = get32(system + kArmedCount);
    uint8_t* records = *reinterpret_cast<uint8_t* const*>(system + kArmedRecords);
    uint8_t* twins = *reinterpret_cast<uint8_t* const*>(system + kArmedTwins);
    uint64_t peer = localPeer();
    if (records == nullptr || peer == 0 || n > 1024) return 0;
    for (uint32_t i = 0; i < n; i++)
    {
        uint8_t* r = records + static_cast<size_t>(i) * kArmedStride;
        uint32_t type = get32(r + kArmedType), row = get32(r + kArmedRow);
        if (get64(r + kArmedPeer) != peer || r[1] != 0 || row >= kGameListMax || type == 0) continue;
        hand->record = r;
        hand->type = type;
        hand->row = row;
        uint8_t* twin = twins != nullptr ? twins + static_cast<size_t>(i) * kTwinStride : nullptr;
        if (twin != nullptr && get32(twin) == type)
        {
            hand->twin = twin;
            g_localPlayer = get32(twin + kTwinPlayer);
        }
        return 1;
    }
    return 0;
}

/* The last write to the in-hand record, looked at again an update later (does the game keep it?). */
HandMoved g_handMoved;

/* Points the in-hand record at row `to`, where its entry is now. Only the local player's record of that type naming
 * `from` is written. The twin (what the thrown ball may take its row from) follows when it names `from` too. */
int handMove(uint32_t type, uint32_t from, uint32_t to, uint32_t count, const char* why)
{
    Hand hand;
    if (to >= count || to >= kGameListMax || !handOf(&hand) || hand.type != type || hand.row != from) return 0;
    put32(hand.record + kArmedRow, to);
    int twin = hand.twin != nullptr && get32(hand.twin + kTwinRow) == from;
    if (twin) put32(hand.twin + kTwinRow, to);
    g_handMoved.pending = 1;
    g_handMoved.type = type;
    g_handMoved.row = to;
    g_handMoved.twin = twin;
    LOG_ONCE(kLogHand, "in hand: type %u's record now names row %u, where its entry is (it named row %u; %s)%s", type,
             to + 1, from + 1, why, twin ? "" : "; its twin was left as it is");
    return 1;
}

/* The rows whose entry changed: the HUD lists' updates clear their flash and linger for a moment (settleRows). */
volatile LONG g_flashRows;
volatile LONG64 g_flashUntil; /* GetTickCount64 */

static int g_bring = -1; /* an item to put in the list whatever the page, since the game is about to use it */

/* Puts page `to` in the list in place of the current one. 1 changed, 0 not possible, -1 held back (not when forced).
 * Following a stratagem in hand, a change is held back only when no row is free for the entry in hand. With page_lock
 * on, a change that would move or replace an entry in hand or being called in is held back. */
int switchPage(uint32_t to, const char* why, int force)
{
    uint8_t* list = localList();
    if (list == nullptr) LOG_ONCE(kLogPage, "page change (%s): no list of the local player (id %llu)", why,
                                  static_cast<unsigned long long>(localPeer()));
    if (list == nullptr) return 0;
    uint32_t n = get32(list + kLoadoutCount);
    if (n > kGameListMax) return 0;
    fitPages(list);
    if (to >= g_pager.pages) return 0;

    int follow = following();
    ULONGLONG ms = GetTickCount64();
    uint64_t now = clockNow();
    Hand hand = { 0 };
    /* in hand, and its record names the row its entry is in (the update's followHand sees to it when not) */
    int inHand = follow && handOf(&hand) && hand.row < n && entryType(list, hand.row) == hand.type;

    uint8_t keep[kGameListMax][kLoadoutSlot];
    int keepSrc[kGameListMax]; /* each one's row in the list now */
    uint32_t kept = 0;
    uint8_t taken[kGameListMax] = { 0 };
    uint8_t placed[kMaxItems] = { 0 }; /* the items this change puts in the list */
    int found[kMaxItems]; /* the items in the list now: where each is, or -1 (used up) */
    for (uint32_t k = 0; k < kMaxItems; k++) found[k] = -1;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || entryType(list, i) != type)) i++;
        if (i == n) continue; /* the game took it out (used up) */
        taken[i] = 1;
        found[k] = static_cast<int>(i);
    }
    int parkRow[kGameListMax]; /* the parked entries in the list now: where each is, or -1 */
    findParks(list, n, taken, parkRow);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i]) continue;
        keepSrc[kept] = static_cast<int>(i);
        memcpy(keep[kept++], list + kLoadoutSlots + i * kLoadoutSlot, kLoadoutSlot);
    }
    /* whose entry the in-hand record names: a pick's, or a parked entry's */
    int handItem = -1, handPark = -1;
    if (inHand)
    {
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (found[k] == static_cast<int>(hand.row)) handItem = static_cast<int>(k);
        for (uint32_t c = 0; c < g_pager.parks; c++)
            if (parkRow[c] == static_cast<int>(hand.row)) handPark = static_cast<int>(c);
    }
    /* the parked entries the game would show now: after the page, so that one coming or going moves no pick's row.
     * One in hand stays until it is thrown, though the game would not show it any more */
    uint8_t tail[kGameListMax][kLoadoutSlot];
    int tailSrc[kGameListMax];
    uint8_t inTail[kGameListMax] = { 0 };
    uint32_t tails = 0;
    for (uint32_t c = 0; c < g_pager.parks && kept + tails < kGameListMax; c++)
    {
        if (g_pager.parkGone[c] || (!g_pager.parkWant[c] && static_cast<int>(c) != handPark) ||
            parkUsedUp(c, parkRow, n))
            continue;
        tailSrc[tails] = parkRow[c];
        memcpy(tail[tails++],
               parkRow[c] >= 0 ? list + kLoadoutSlots + static_cast<uint32_t>(parkRow[c]) * kLoadoutSlot :
               g_pager.parkState[c], kLoadoutSlot);
        inTail[c] = 1;
    }

    /* The items that go in the list, by what puts them there: 1 the page, 2 in hand, 3 asked for (g_bring), 4 held by
     * an earlier change and not done yet (still being called in, or just thrown). */
    uint8_t want[kMaxItems] = { 0 };
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        /* a pick that was in the list and is not there any more was used up. Not when the list was full: then an entry
         * appended since has its row (the game's appends write over row 16), and it goes back in from its state here */
        if (g_pager.gone[k] || (g_pager.shown[k] && found[k] < 0 && n < kGameListMax)) continue;
        if (k >= pageFirst(to) && k < pageEnd(to)) want[k] = 1;
        else if (!follow) continue;
        else if (static_cast<int>(k) == handItem) want[k] = 2;
        else if (static_cast<int>(k) == g_bring) want[k] = 3;
        else if (g_pager.held[k] && found[k] >= 0 &&
                 (callingIn(list + kLoadoutSlots + static_cast<uint32_t>(found[k]) * kLoadoutSlot, now) ||
                  ms < g_pager.heldUntil[k]))
            want[k] = 4;
    }

    /* The game's entries go first, then the page, the held entries and the parked ones. The page comes after every
     * entry that stays: the HUD draws granted entries (the mission's, another mod's) before the picks, in the list's
     * order, so with the page in front of the game's trailing entries (an objective's stratagem, Eagle Rearm) an added
     * stratagem on the page came before them and they moved from page to page. */
    uint8_t out[kGameListMax][kLoadoutSlot];
    int src[kGameListMax]; /* each one's row in the list now, or -1 */
    uint8_t held[kMaxItems] = { 0 };
    uint32_t count = 0, put = 0, heldIn = 0, room = kGameListMax - kept - tails;
    int noRow = 0; /* the entry in hand found no row */
    for (uint32_t i = 0; i < kept; i++)
    {
        src[count] = keepSrc[i];
        memcpy(out[count++], keep[i], kLoadoutSlot);
    }
    for (uint8_t by = 1; by <= 4; by++)
        for (uint32_t k = 0; k < g_pager.items; k++)
        {
            if (want[k] != by) continue;
            if (put >= room)
            {
                if (by == 2) noRow = 1;
                continue;
            }
            /* a pick in the list comes from the list (its state here is as of the last change) */
            src[count] = found[k];
            memcpy(out[count++], found[k] >= 0 ? list + kLoadoutSlots + static_cast<uint32_t>(found[k]) * kLoadoutSlot :
                   g_pager.state[k], kLoadoutSlot);
            placed[k] = 1;
            put++;
            if (by > 1) { held[k] = 1; heldIn++; }
        }
    for (uint32_t t = 0; t < tails && count < kGameListMax; t++)
    {
        src[count] = tailSrc[t];
        memcpy(out[count++], tail[t], kLoadoutSlot);
    }

    if (follow)
    {
        if (noRow && !force)
        {
            if (!g_refitting)
                LOG_ONCE(kLogPage, "page change (%s) held back: type %u is in hand and page %u leaves no free row for it "
                         "(the game's %u, %u parked in, %u of the page)", why, hand.type, to + 1, kept, tails, put);
            return -1;
        }
    }
    else
    {
        /* the rows the game ties to a stratagem by their index: named by an in-hand record (which is not waited for
         * longer than kArmedHoldMs, in case it outlives the throw), and those being called in, whose HUD row holds its
         * state for 1.5 s after */
        static ULONGLONG armedSince;
        static const uint8_t* stale; /* a record not waited for any more, while it names the same row */
        static int staleRow = -1;
        const uint8_t* record = nullptr;
        int armed = force ? -1 : armedRow(&record);
        if (!force && record == nullptr) stale = nullptr;
        if (armed >= 0 && record == stale && armed == staleRow) armed = -1;
        else if (armed >= 0 && armedSince != 0 && GetTickCount64() - armedSince > kArmedHoldMs)
        {
            LOG_ONCE(kLogPage, "page change (%s): row %d is still named in hand after %u ms; not waited for", why,
                     armed + 1, kArmedHoldMs);
            stale = record;
            staleRow = armed;
            armed = -1;
        }
        for (uint32_t i = 0; i < n && !force; i++)
        {
            const uint8_t* e = list + kLoadoutSlots + i * kLoadoutSlot;
            int calling = callingIn(e, now);
            if ((!calling && static_cast<int>(i) != armed) || (i < count && get32(out[i]) == get32(e))) continue;
            if (calling) armedSince = 0;
            else if (armedSince == 0) armedSince = GetTickCount64();
            /* (the refit asks again every update: not logged) */
            if (!g_refitting)
                LOG_ONCE(kLogPage, "page change (%s) held back: type %u in row %u is %s (call-in ends in %d ms)", why,
                         get32(e), i + 1, calling ? "being called in" : "in hand",
                         static_cast<int>((static_cast<int64_t>(get64(e + kEntryCallEnd)) - static_cast<int64_t>(now)) /
                                          1000));
            return -1;
        }
        armedSince = 0;
    }

    uint32_t oldType[kGameListMax];
    for (uint32_t i = 0; i < n; i++) oldType[i] = entryType(list, i);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        if (found[k] < 0)
        {
            if (n < kGameListMax) g_pager.gone[k] = 1; /* used up */
            else LOG_ONCE(kLogPage, "pages: type %u lost its row in a full list; kept as it was at the last change",
                          get32(g_pager.state[k]));
            continue;
        }
        memcpy(g_pager.state[k], list + kLoadoutSlots + static_cast<uint32_t>(found[k]) * kLoadoutSlot, kLoadoutSlot);
    }
    memcpy(g_pager.shown, placed, sizeof g_pager.shown);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (held[k] && want[k] != 4) g_pager.heldUntil[k] = ms + kHeldGraceMs; /* in hand, or about to be used */
        if (held[k] && !g_pager.held[k])
            LOG_ONCE(kLogHand, "held: type %u of page %u stays in the list on page %u (%s)", get32(g_pager.state[k]),
                     g_pager.perPage != 0 ? k / g_pager.perPage + 1 : 0, to + 1,
                     want[k] == 2 ? "in hand" : "about to be used");
        if (!held[k] && g_pager.held[k] && !placed[k])
            LOG_ONCE(kLogHand, "held: type %u is done and out of the list again", get32(g_pager.state[k]));
    }
    memcpy(g_pager.held, held, sizeof g_pager.held);
    /* the parked entries, the same way: one in the list keeps its state from there, in or out */
    uint32_t parkedNow = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        if (g_pager.parkGone[c]) continue;
        uint32_t type = get32(g_pager.parkState[c]);
        if (parkRow[c] >= 0)
            memcpy(g_pager.parkState[c], list + kLoadoutSlots + static_cast<uint32_t>(parkRow[c]) * kLoadoutSlot,
                   kLoadoutSlot);
        else if (parkUsedUp(c, parkRow, n))
        {
            g_pager.parkGone[c] = 1;
            LOG_ONCE(kLogPark, "parking: type %u left the list (used up); not put back", type);
            continue;
        }
        else if (g_pager.parkIn[c])
            LOG_ONCE(kLogPark, "parking: type %u lost its row in a full list; kept as it was at the last change", type);
        if (inTail[c] != (parkRow[c] >= 0))
            LOG_ONCE(kLogPark, "parking: type %u %s (page %u of %u, %u picks in, list %u -> %u)", type,
                     inTail[c] ? "can be used: in the list" : "can't be used now: out of the list", to + 1, g_pager.pages,
                     put, n, count);
        g_pager.parkIn[c] = inTail[c];
        if (!inTail[c]) parkedNow++;
    }
    uint8_t* slots = list + kLoadoutSlots;
    memcpy(slots, out, static_cast<size_t>(count) * kLoadoutSlot);
    if (count < n) memset(slots + count * kLoadoutSlot, 0, static_cast<size_t>(n - count) * kLoadoutSlot);
    put32(list + kLoadoutCount, count);
    g_pager.page = to;

    /* the rows that show another entry now must not keep the flash of the one before */
    LONG changed = 0;
    for (uint32_t i = 0; i < kGameListMax; i++)
        if ((i < count ? get32(out[i]) : 0) != (i < n ? oldType[i] : 0)) changed |= static_cast<LONG>(1) << i;
    if (changed != 0)
    {
        InterlockedExchange64(&g_flashUntil, static_cast<LONG64>(ms + kFlashLiveMs));
        InterlockedOr(&g_flashRows, changed);
    }
    if (inHand)
    {
        uint32_t j = 0;
        while (j < count && src[j] != static_cast<int>(hand.row)) j++;
        if (j == count)
            LOG_ONCE(kLogHand, "in hand: type %u's entry (row %u) is out of the list after this change (%s)", hand.type,
                     hand.row + 1, why);
        else if (j != hand.row) handMove(hand.type, hand.row, j, count, why);
    }
    if (g_parkRefit) return 1; /* the same page, around a parked entry: its own lines above */
    LOG_ONCE(kLogPage, "page %u of %u (%s): %u picks in (%u held from other pages), the game's %u kept, %u parked, list "
             "%u -> %u", to + 1, g_pager.pages, why, put, heldIn, kept, parkedNow, n, count);
    if (now != 0) g_viewUntil = now + 8000000ull;
    return 1;
}

/* Before a loadout goes to the mission, the game's systems add their entries: the mission's stratagems in front of the
 * picks, linked ones (Eagle Rearm) and others after. Over 16 in all, the picks past the first page come out of the
 * record into the pages. Without room for a page of at least kMinPage, the last picks are left out instead. */
void augmentHook(uint8_t* record)
{
    uint32_t picks = record != nullptr ? get32(record + kLoadoutCount) : 0;
    if (record == nullptr || picks > kMaxSlots)
    {
        g_augment(record);
        /* not a loadout of this mod's: its first 16 at most go on (the player history takes no more) */
        uint32_t now = record != nullptr ? get32(record + kLoadoutCount) : 0;
        if (now > kGameListMax && now <= kLoadoutMax)
        {
            memset(record + kLoadoutSlots + kGameListMax * kLoadoutSlot, 0,
                   static_cast<size_t>(now - kGameListMax) * kLoadoutSlot);
            put32(record + kLoadoutCount, kGameListMax);
            LOG_ONCE(kLogGuard, "record %p: %u entries after the game's additions; it keeps its first 16",
                     static_cast<void*>(record), now);
        }
        return;
    }
    uint32_t pickTypes[kMaxSlots];
    for (uint32_t j = 0; j < picks; j++) pickTypes[j] = entryType(record, j);
    g_augment(record);
    uint32_t after = get32(record + kLoadoutCount);
    if (after > kLoadoutMax) return;

    int pickOf[kLoadoutMax]; /* the entry's pick index, or -1 for the game's */
    uint32_t matched = 0;
    for (uint32_t i = 0; i < after; i++)
    {
        pickOf[i] = -1;
        if (matched < picks && entryType(record, i) == pickTypes[matched]) pickOf[i] = static_cast<int>(matched++);
    }
    uint32_t added = after - matched;
    if (after <= kGameListMax)
    {
        /* Every caller applies a loadout to the mission (ready-up, the game's rebuilds). One that fits goes as it is,
         * in one page; the pages start during the mission if other mods add theirs to the list (fitPages). */
        g_pager.active = 0;
        if (picks == 0 || matched != picks || added > kGameListMax) return;
        memset(&g_pager, 0, sizeof g_pager);
        g_pager.picks = g_pager.items = g_pager.inRecord = picks;
        g_pager.perPage = kGameListMax - added > kListSpare ? kGameListMax - added - kListSpare : 1;
        if (g_pager.perPage < picks) g_pager.perPage = picks; /* they are all in the list until fitPages counts */
        g_pager.pages = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + kLoadoutSlots + i * kLoadoutSlot;
            if (pickOf[i] < 0) { g_pager.fixedTypes[g_pager.fixed++] = get32(e); continue; }
            memcpy(g_pager.fresh[pickOf[i]], e, kLoadoutSlot);
            memcpy(g_pager.state[pickOf[i]], e, kLoadoutSlot);
            g_pager.shown[pickOf[i]] = 1;
        }
        g_pager.active = 1;
        LOG_ONCE(kLogPage, "record %p: %u picks and %u the game added: %u in all, one page", static_cast<void*>(record),
                 picks, added, after);
        return;
    }
    char addedList[kLoadoutMax * 12] = "";
    for (uint32_t i = 0; i < after; i++)
        if (pickOf[i] < 0 && lstrlenA(addedList) + 12 < static_cast<int>(sizeof addedList))
        {
            char one[12];
            wsprintfA(one, addedList[0] ? " %u" : "%u", entryType(record, i));
            lstrcatA(addedList, one);
        }

    /* Parks the game's entries the player can't use yet (see "parking"), unless that leaves no room for a page. */
    uint8_t park[kLoadoutMax] = { 0 };
    uint32_t parks = 0;
    char parkedList[kGameListMax * 12] = "";
    if (g_parkOk && matched == picks && added >= kParkFrom)
        for (uint32_t i = 0; i < after && parks < kGameListMax; i++)
        {
            uint32_t type = entryType(record, i), j = 0;
            if (pickOf[i] >= 0 || !parkable(type)) continue;
            while (j < i && !(park[j] && entryType(record, j) == type)) j++;
            if (j < i) continue; /* a second entry of a type stays */
            park[i] = 1;
            parks++;
            char one[12];
            wsprintfA(one, parkedList[0] ? " %u" : "%u", type);
            lstrcatA(parkedList, one);
        }
    if (g_parkOk && matched == picks && added >= kParkFrom)
    {
        /* what the choice was made from: each of the game's entries with its info row's loadout flags (+128) and the
         * kind of area it is tied to (+124, which kRvaAvailable looks the player up in) */
        char infoList[kLoadoutMax * 28] = "";
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* info = pickOf[i] < 0 ? stratagemInfo(entryType(record, i)) : nullptr;
            if (info == nullptr || lstrlenA(infoList) + 28 >= static_cast<int>(sizeof infoList)) continue;
            char one[28];
            wsprintfA(one, " %u:%X:%u%s", entryType(record, i), get32(info + kInfoFlags), get32(info + 124u),
                      park[i] ? "p" : "");
            lstrcatA(infoList, one);
        }
        LOG_ONCE(kLogPark, "parking: the game's entries, type:flags:area (p: can be parked):%s", infoList);
    }
    if (parks != 0 && added - parks + kListSpare + kMinPage > kGameListMax)
    {
        memset(park, 0, sizeof park);
        parks = 0;
    }
    uint32_t stay = added - parks;

    uint8_t out[kGameListMax][kLoadoutSlot];
    uint32_t count = 0;
    if (matched == picks && stay + kListSpare + kMinPage <= kGameListMax)
    {
        memset(&g_pager, 0, sizeof g_pager);
        g_pager.picks = g_pager.items = picks;
        g_pager.perPage = kGameListMax - kListSpare - stay;
        g_pager.inRecord = picks < g_pager.perPage ? picks : g_pager.perPage;
        g_pager.pages = (picks + g_pager.perPage - 1) / g_pager.perPage;
        g_pager.paged = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + kLoadoutSlots + i * kLoadoutSlot;
            if (park[i])
            {
                memcpy(g_pager.parkFresh[g_pager.parks], e, kLoadoutSlot);
                memcpy(g_pager.parkState[g_pager.parks++], e, kLoadoutSlot);
                continue;
            }
            if (pickOf[i] < 0 && g_pager.fixed < kGameListMax) g_pager.fixedTypes[g_pager.fixed++] = get32(e);
            if (pickOf[i] >= 0)
            {
                memcpy(g_pager.fresh[pickOf[i]], e, kLoadoutSlot);
                memcpy(g_pager.state[pickOf[i]], e, kLoadoutSlot);
                if (static_cast<uint32_t>(pickOf[i]) >= g_pager.perPage) continue;
                g_pager.shown[pickOf[i]] = 1;
            }
            memcpy(out[count++], e, kLoadoutSlot);
        }
        g_pager.active = 1;
        LOG_ONCE(kLogPage, "record %p: %u picks and %u the game added (types %s): %u pages of %u picks (local player "
                 "id %llu)", static_cast<void*>(record), picks, added, addedList, g_pager.pages, g_pager.perPage,
                 static_cast<unsigned long long>(localPeer()));
        if (parks != 0)
            LOG_ONCE(kLogPark, "parking: %u of the game's %u entries are out of the list until they can be used (types "
                     "%s); %u stay", parks, added, parkedList, stay);
    }
    else
    {
        /* drop the last picks (past the game's four) until it fits, then the end */
        uint32_t over = after - kGameListMax, dropped = 0;
        for (uint32_t i = after; i-- > 0 && dropped < over;)
            if (pickOf[i] >= static_cast<int>(kGameSlots)) { pickOf[i] = -2; dropped++; }
        for (uint32_t i = 0; i < after && count < kGameListMax; i++)
            if (pickOf[i] != -2) memcpy(out[count++], record + kLoadoutSlots + i * kLoadoutSlot, kLoadoutSlot);
        LOG_ONCE(kLogGuard, "record %p: %u picks (%u found again) and %u the game added (types %s): no room for pages; "
                 "left out: %u extra pick(s), %u kept", static_cast<void*>(record), picks, matched, added, addedList,
                 dropped, count);
    }
    memcpy(record + kLoadoutSlots, out, static_cast<size_t>(count) * kLoadoutSlot);
    memset(record + kLoadoutSlots + count * kLoadoutSlot, 0, static_cast<size_t>(after - count) * kLoadoutSlot);
    put32(record + kLoadoutCount, count);
}

/* A reset of the local player's list (its count drops; the game fills it again from the record after) starts the
 * pages over too: fresh uses and cooldowns, page 1, which is what the record holds. */
uint64_t resetHook(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group)
{
    const uint8_t* list = g_pager.active ? localList() : nullptr;
    uint32_t before = list != nullptr ? get32(list + kLoadoutCount) : 0;
    uint64_t result = g_reset(unused, peer, preset, group);
    if (list != nullptr && get32(list + kLoadoutCount) < before)
    {
        memcpy(g_pager.state, g_pager.fresh, sizeof g_pager.state);
        memset(g_pager.gone, 0, sizeof g_pager.gone);
        g_pager.page = 0;
        /* the entries taken in are not in the record: they go, and whoever added them adds them again or not */
        g_pager.items = g_pager.picks;
        if (g_pager.inRecord != 0)
        {
            g_pager.perPage = g_pager.inRecord;
            g_pager.pages = (g_pager.picks + g_pager.perPage - 1) / g_pager.perPage;
        }
        for (uint32_t k = 0; k < kMaxItems; k++) g_pager.shown[k] = k < g_pager.inRecord;
        memset(g_pager.held, 0, sizeof g_pager.held);
        memset(g_pager.heldUntil, 0, sizeof g_pager.heldUntil);
        memset(g_pager.rearm, 0, sizeof g_pager.rearm);
        /* the parked entries are not in the record either: all out again, as at ready-up */
        memcpy(g_pager.parkState, g_pager.parkFresh, sizeof g_pager.parkState);
        memset(g_pager.parkIn, 0, sizeof g_pager.parkIn);
        memset(g_pager.parkGone, 0, sizeof g_pager.parkGone);
        memset(g_pager.parkRearm, 0, sizeof g_pager.parkRearm);
        for (uint32_t c = 0; c < kGameListMax; c++) g_pager.parkWant[c] = 0;
        LOG_ONCE(kLogPage, "pages: the local list was reset (%u before); back to page 1", before);
    }
    return result;
}

/* After a mission the lobby takes each player's loadout back from their in-mission list: the local one gets all its
 * picks again (not the page shown plus the game's own), so the loadout screen and the profile keep every slot. */
uint8_t* copyLoadoutHook(uint64_t unused, uint8_t* out, uint64_t peer)
{
    uint8_t* result = g_copyLoadout(unused, out, peer);
    if (!g_pager.active || !g_pager.paged || out == nullptr || out[0] == 0 || peer != localPeer()) return result;
    uint8_t* record = out + 8;
    uint32_t n = get32(record + kLoadoutCount);
    if (n > kLoadoutMax) return result;
    for (uint32_t k = 0; k < g_pager.picks; k++)
        memcpy(record + kLoadoutSlots + k * kLoadoutSlot, g_pager.fresh[k], kLoadoutSlot);
    if (n > g_pager.picks)
        memset(record + kLoadoutSlots + g_pager.picks * kLoadoutSlot, 0,
               static_cast<size_t>(n - g_pager.picks) * kLoadoutSlot);
    put32(record + kLoadoutCount, g_pager.picks);
    /* the game copies it often during a mission too (lookups by type: every pick is there, with its fresh uses) */
    LOG_ONCE(kLogCopy, "loadout copied from the mission: %u entries there, the %u picks put in its place", n,
             g_pager.picks);
    return result;
}

/* The mission's packages are requested for the list's types when it loads: with every page in the list for that
 * moment, all of them load (and the copy the release walks later holds them all). */
void loadAssetsHook(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra)
{
    uint8_t* list = entry != nullptr ? entry + kHistoryList : nullptr;
    if (list == nullptr || !g_pager.active || get64(entry) != localPeer())
    {
        g_loadAssets(entry, stage, ack, by, extra);
        return;
    }
    uint32_t n = get32(list + kLoadoutCount), count = n;
    if (n > kGameListMax)
    {
        g_loadAssets(entry, stage, ack, by, extra);
        return;
    }
    for (uint32_t k = 0; k < g_pager.items && count < kHistoryMax; k++)
    {
        if (g_pager.gone[k] || g_pager.shown[k]) continue;
        memcpy(list + kLoadoutSlots + count++ * kLoadoutSlot, g_pager.state[k], kLoadoutSlot);
    }
    for (uint32_t c = 0; c < g_pager.parks && count < kHistoryMax; c++)
    {
        if (g_pager.parkGone[c] || g_pager.parkIn[c]) continue;
        memcpy(list + kLoadoutSlots + count++ * kLoadoutSlot, g_pager.parkState[c], kLoadoutSlot);
    }
    put32(list + kLoadoutCount, count);
    g_loadAssets(entry, stage, ack, by, extra);
    memset(list + kLoadoutSlots + n * kLoadoutSlot, 0, static_cast<size_t>(count - n) * kLoadoutSlot);
    put32(list + kLoadoutCount, n);
    LOG_ONCE(kLogPage, "player history load (stage %u): %u in the list, %u from the other pages with it", stage, n,
             count - n);
}

/* Puts item k in the list as a held entry, the page as it is: 1 when it is there after. */
int bring(uint32_t k, const char* why)
{
    if (!following()) return 0;
    g_bring = static_cast<int>(k);
    int changed = switchPage(g_pager.page, why, 1);
    g_bring = -1;
    return changed > 0 && g_pager.shown[k];
}

/* A thrown stratagem names its slot in the list as it was when its code went in. After a page change that slot may
 * hold another: point it at its type's entry, first putting that entry in the list if it is out (or, when no row is
 * free or the pages are locked, changing to the page that holds it). */
static uint64_t callActivate(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    int was = g_activatingLocal;
    g_activatingLocal = peer == localPeer();
    uint64_t result = g_activate(unused, peer, armed, where, flag);
    g_activatingLocal = was;
    return result;
}

uint64_t activateHook(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    uint8_t* list = g_pager.active && armed != nullptr && peer == localPeer() ? localList() : nullptr;
    if (list == nullptr) return callActivate(unused, peer, armed, where, flag);
    uint32_t type = armed[0], slot = armed[1], n = get32(list + kLoadoutCount);
    const uint8_t* record;
    int inHand = armedRow(&record);
    LOG_ONCE(kLogHand, "activation: type %u, slot %u (now type %u there), page %u, in-hand record's row %d", type,
             slot + 1, slot < n && slot < kGameListMax ? entryType(list, slot) : 0, g_pager.page + 1, inHand + 1);
    if (n > kGameListMax || (slot < n && entryType(list, slot) == type)) return callActivate(unused, peer, armed, where, flag);

    uint32_t i = 0;
    while (i < n && entryType(list, i) != type) i++;
    if (i == n) fitPages(list);
    if (i == n)
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (!g_pager.gone[k] && get32(g_pager.state[k]) == type && !g_pager.shown[k])
            {
                if (bring(k, "a stratagem landing") || switchPage(k / g_pager.perPage, "a stratagem in hand", 1) > 0)
                {
                    n = get32(list + kLoadoutCount);
                    for (i = 0; i < n && entryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
        for (uint32_t c = 0; c < g_pager.parks; c++)
            if (!g_pager.parkGone[c] && get32(g_pager.parkState[c]) == type)
            {
                /* in hand since before it was parked: back in the list for its use (parkAsk parks it again after) */
                g_pager.parkWant[c] = 1;
                if (switchPage(g_pager.page, "a parked stratagem in hand", 1) > 0)
                {
                    n = get32(list + kLoadoutCount);
                    for (i = 0; i < n && entryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(kLogHand, "activation: type %u (slot %u) is in no page; left to the game", type, slot + 1);
        return callActivate(unused, peer, armed, where, flag);
    }
    LOG_ONCE(kLogHand, "activation: type %u was slot %u, now %u", type, slot + 1, i + 1);
    armed[1] = i;
    uint64_t result = callActivate(unused, peer, armed, where, flag);
    armed[1] = slot;
    return result;
}

/* The same for a thrown stratagem that ends without being activated: the game stamps the time on the entry in the
 * ball's slot and the HUD row shows it for 2 s. The local player's ball is told by the player's u32 id, known from the
 * in-hand record's twin once a stratagem has been in hand (any ball that ends was). */
void ballEndedHook(uint64_t unused, uint32_t player, uint32_t* ball)
{
    uint8_t* list = g_pager.active && ball != nullptr && g_localPlayer != 0 && player == g_localPlayer ? localList() :
                    nullptr;
    uint32_t n = list != nullptr ? get32(list + kLoadoutCount) : 0;
    if (list == nullptr || n > kGameListMax)
    {
        g_ballEnded(unused, player, ball);
        return;
    }
    uint32_t type = ball[0], slot = ball[1], i = 0;
    LOG_ONCE(kLogHand, "a thrown stratagem ended without an activation: type %u, slot %u (now type %u there), page %u",
             type, slot + 1, slot < n ? entryType(list, slot) : 0, g_pager.page + 1);
    if (slot < n && entryType(list, slot) == type)
    {
        g_ballEnded(unused, player, ball);
        return;
    }
    while (i < n && entryType(list, i) != type) i++;
    if (i == n)
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (!g_pager.gone[k] && get32(g_pager.state[k]) == type && !g_pager.shown[k])
            {
                if (bring(k, "a thrown stratagem that ended"))
                {
                    n = get32(list + kLoadoutCount);
                    for (i = 0; i < n && entryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(kLogHand, "a thrown stratagem ended: type %u (slot %u) is not in the list; left to the game", type, slot + 1);
        g_ballEnded(unused, player, ball);
        return;
    }
    LOG_ONCE(kLogHand, "a thrown stratagem ended: type %u was slot %u, now %u", type, slot + 1, i + 1);
    ball[1] = i;
    g_ballEnded(unused, player, ball);
    ball[1] = slot;
}

void listOpenHook(uint8_t* hud, uint8_t open)
{
    g_listOpen(hud, open);
    g_listIsOpen = hud != nullptr && hud[kHudListOpen] != 0;
}

} // namespace mss
