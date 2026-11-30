// ---- the stratagem in hand ----------------------------------------------------------------------
#include "mss_mi_hand.hpp"

#include "mss_game.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_state.hpp"

using globals::activatingLocal;
using globals::flashRows;
using globals::flashUntil;
using globals::followOk;
using globals::handMoved;
using globals::hfGame;
using globals::listIsOpen;
using globals::localPlayer;
using globals::pager;
using globals::parkOk;
using globals::parkRefit;
using globals::refitting;
using globals::viewUntil;
using hand::Hand;
using hand::Moved;

namespace
{

// What the game ties to a list row past the frame it reads it in
// (research/page-change-findings.md):
//   in hand: the in-hand record names the row (rva::kHandSet). The HUD shows that row as the one in
//     hand and the input keeps it from being taken again, whatever entry is in it;
//   thrown: the ball carries {type, row} to its activation (rva::kActivate) or to its end without
//   one (rva::kBallEnded);
//   called in: nothing. The uses, the cooldown and the call-in's end are in the entry and move with
//     it, and the HUD row works out "being called in" from its entry every frame. It only holds
//     that state for 1.5 s after the call-in's end (row + label::kRowFlash), whatever entry it
//     shows then.
// So with page_lock off a page change needs no holding back. The entry in hand stays in the list in
// a row the page leaves free (it is "held") and the record is pointed at that row. The ball's row
// is pointed at its type's entry when the game uses it, and the rows whose entry changed lose their
// flash. A held entry leaves the list again once it has landed and been called in. With page_lock
// on none of this runs and a change waits.

constexpr uint32_t kArmedPeer = 16u;
constexpr uint32_t kArmedRow = 24u;
constexpr uint32_t kArmedTwins = 80u;
constexpr uint32_t kTwinStride = 76u;
constexpr uint32_t kTwinPlayer = 8u;
// how long the HUD lists' updates clear the flash of the rows that changed
constexpr uint32_t kFlashLiveMs = 300u;

// an item to put in the list whatever the page, since the game is about to use it
int bringItem = -1;

// A thrown stratagem names its slot in the list as it was when its code went in. After a page
// change that slot may
// hold another: point it at its type's entry, first putting that entry in the list if it is out
// (or, when no row is free or the pages are locked, changing to the page that holds it).
uint64_t callActivate(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    int was = activatingLocal;
    activatingLocal = peer == game::localPeer();
    uint64_t result = original::activate(unused, peer, armed, where, flag);
    activatingLocal = was;
    return result;
}

} // namespace

namespace hand
{

// The local player's in-hand record: 1 when a stratagem is in hand.
int read(Hand* hand)
{
    memset(hand, 0, sizeof *hand);
    if (!followOk)
        return 0;
    uint8_t* system = *reinterpret_cast<uint8_t* const*>(hfGame + rva::kGArmed);
    if (system == nullptr)
        return 0;
    uint32_t n = game::get32(system + kArmedCount);
    uint8_t* records = *reinterpret_cast<uint8_t* const*>(system + kArmedRecords);
    uint8_t* twins = *reinterpret_cast<uint8_t* const*>(system + kArmedTwins);
    uint64_t peer = game::localPeer();
    if (records == nullptr || peer == 0 || n > 1024)
        return 0;
    for (uint32_t i = 0; i < n; i++)
    {
        uint8_t* r = records + static_cast<size_t>(i) * kArmedStride;
        uint32_t type = game::get32(r + kArmedType);
        uint32_t row = game::get32(r + kArmedRow);
        if (game::get64(r + kArmedPeer) != peer || r[1] != 0 || row >= game::kGameListMax ||
            type == 0)
            continue;
        hand->record = r;
        hand->type = type;
        hand->row = row;
        uint8_t* twin = twins != nullptr ? twins + static_cast<size_t>(i) * kTwinStride : nullptr;
        if (twin != nullptr && game::get32(twin) == type)
        {
            hand->twin = twin;
            localPlayer = game::get32(twin + kTwinPlayer);
        }
        return 1;
    }
    return 0;
}

} // namespace hand

namespace globals
{

// The last write to the in-hand record, looked at again an update later (does the game keep it?).
Moved handMoved;

} // namespace globals

namespace hand
{

// Points the in-hand record at row `to`, where its entry is now. Only the local player's record of
// that type naming `from` is written. The twin (what the thrown ball may take its row from) follows
// when it names `from` too.
int move(uint32_t type, uint32_t from, uint32_t to, uint32_t count, const char* why)
{
    Hand hand;
    if (to >= count || to >= game::kGameListMax || !read(&hand) || hand.type != type ||
        hand.row != from)
        return 0;
    game::put32(hand.record + kArmedRow, to);
    int twin = hand.twin != nullptr && game::get32(hand.twin + kTwinRow) == from;
    if (twin)
        game::put32(hand.twin + kTwinRow, to);
    handMoved.pending = 1;
    handMoved.type = type;
    handMoved.row = to;
    handMoved.twin = twin;
    LOG_ONCE(
        logs::kHand,
        "in hand: type %u's record now names row %u, where its entry is (it named row %u; %s)%s",
        type,
        to + 1,
        from + 1,
        why,
        twin ? "" : "; its twin was left as it is");
    return 1;
}

} // namespace hand

namespace globals
{

// The rows whose entry changed: the HUD lists' updates clear their flash and linger for a moment
// (label::settleRows).
volatile LONG flashRows;
volatile LONG64 flashUntil; // GetTickCount64

} // namespace globals

namespace pages
{

// Puts page `to` in the list in place of the current one. 1 changed, 0 not possible, -1 held back
// (not when forced). Following a stratagem in hand, a change is held back only when no row is free
// for the entry in hand. With page_lock on, a change that would move or replace an entry in hand or
// being called in is held back.
int switchTo(uint32_t to, const char* why, int force)
{
    uint8_t* list = localList();
    if (list == nullptr)
        LOG_ONCE(logs::kPage,
                 "page change (%s): no list of the local player (id %llu)",
                 why,
                 static_cast<unsigned long long>(game::localPeer()));
    if (list == nullptr)
        return 0;
    uint32_t n = game::get32(list + game::kLoadoutCount);
    if (n > game::kGameListMax)
        return 0;
    fit(list);
    if (to >= pager.pages)
        return 0;

    int follow = hand::following();
    ULONGLONG ms = GetTickCount64();
    uint64_t now = game::clockNow();
    Hand hand = {0};
    // in hand, and its record names the row its entry is in (the update's follow sees to it when
    // not)
    int inHand =
        follow && hand::read(&hand) && hand.row < n && entryType(list, hand.row) == hand.type;

    uint8_t keep[game::kGameListMax][game::kLoadoutSlot];
    int keepSrc[game::kGameListMax]; // each one's row in the list now
    uint32_t kept = 0;
    uint8_t taken[game::kGameListMax] = {0};
    uint8_t placed[kMaxItems] = {0}; // the items this change puts in the list
    int found[kMaxItems];            // the items in the list now: where each is, or -1 (used up)
    for (uint32_t k = 0; k < kMaxItems; k++)
        found[k] = -1;
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.shown[k] || pager.gone[k])
            continue;
        uint32_t type = game::get32(pager.state[k]);
        uint32_t i = 0;
        while (i < n && (taken[i] || entryType(list, i) != type))
            i++;
        if (i == n)
            continue; // the game took it out (used up)
        taken[i] = 1;
        found[k] = static_cast<int>(i);
    }
    int parkRow[game::kGameListMax]; // the parked entries in the list now: where each is, or -1
    parking::findRows(list, n, taken, parkRow);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i])
            continue;
        keepSrc[kept] = static_cast<int>(i);
        memcpy(keep[kept++],
               list + game::kLoadoutSlots + i * game::kLoadoutSlot,
               game::kLoadoutSlot);
    }
    // whose entry the in-hand record names: a pick's, or a parked entry's
    int handItem = -1;
    int handPark = -1;
    if (inHand)
    {
        for (uint32_t k = 0; k < pager.items; k++)
            if (found[k] == static_cast<int>(hand.row))
                handItem = static_cast<int>(k);
        for (uint32_t c = 0; c < pager.parks; c++)
            if (parkRow[c] == static_cast<int>(hand.row))
                handPark = static_cast<int>(c);
    }
    // the parked entries the game would show now: after the page, so that one coming or going moves
    // no pick's row. One in hand stays until it is thrown, though the game would not show it any
    // more
    uint8_t tail[game::kGameListMax][game::kLoadoutSlot];
    int tailSrc[game::kGameListMax];
    uint8_t inTail[game::kGameListMax] = {0};
    uint32_t tails = 0;
    for (uint32_t c = 0; c < pager.parks && kept + tails < game::kGameListMax; c++)
    {
        if (pager.parkGone[c] || (!pager.parkWant[c] && static_cast<int>(c) != handPark) ||
            parking::usedUp(c, parkRow, n))
            continue;
        tailSrc[tails] = parkRow[c];
        memcpy(tail[tails++],
               parkRow[c] >= 0 ? list + game::kLoadoutSlots +
                                     static_cast<uint32_t>(parkRow[c]) * game::kLoadoutSlot
                               : pager.parkState[c],
               game::kLoadoutSlot);
        inTail[c] = 1;
    }

    // The items that go in the list, by what puts them there: 1 the page, 2 in hand, 3 asked for
    // (bringItem), 4 held by an earlier change and not done yet (still being called in, or just
    // thrown).
    uint8_t want[kMaxItems] = {0};
    for (uint32_t k = 0; k < pager.items; k++)
    {
        // a pick that was in the list and is not there any more was used up. Not when the list was
        // full: then an entry appended since has its row (the game's appends write over row 16),
        // and it goes back in from its state here
        if (pager.gone[k] || (pager.shown[k] && found[k] < 0 && n < game::kGameListMax))
            continue;
        if (k >= firstOf(to) && k < endOf(to))
            want[k] = 1;
        else if (!follow)
            continue;
        else if (static_cast<int>(k) == handItem)
            want[k] = 2;
        else if (static_cast<int>(k) == bringItem)
            want[k] = 3;
        else if (pager.held[k] && found[k] >= 0 &&
                 (callingIn(list + game::kLoadoutSlots +
                                static_cast<uint32_t>(found[k]) * game::kLoadoutSlot,
                            now) ||
                  ms < pager.heldUntil[k]))
            want[k] = 4;
    }

    // The game's entries go first, then the page, the held entries and the parked ones. The page
    // comes after every
    // entry that stays: the HUD draws granted entries (the mission's, another mod's) before the
    // picks, in the list's order, so with the page in front of the game's trailing entries (an
    // objective's stratagem, Eagle Rearm) an added stratagem on the page came before them and they
    // moved from page to page.
    uint8_t out[game::kGameListMax][game::kLoadoutSlot];
    int src[game::kGameListMax]; // each one's row in the list now, or -1
    uint8_t held[kMaxItems] = {0};
    uint32_t count = 0;
    uint32_t put = 0;
    uint32_t heldIn = 0;
    uint32_t room = game::kGameListMax - kept - tails;
    int noRow = 0; // the entry in hand found no row
    for (uint32_t i = 0; i < kept; i++)
    {
        src[count] = keepSrc[i];
        memcpy(out[count++], keep[i], game::kLoadoutSlot);
    }
    for (uint8_t by = 1; by <= 4; by++)
        for (uint32_t k = 0; k < pager.items; k++)
        {
            if (want[k] != by)
                continue;
            if (put >= room)
            {
                if (by == 2)
                    noRow = 1;
                continue;
            }
            // a pick in the list comes from the list (its state here is as of the last change)
            src[count] = found[k];
            memcpy(out[count++],
                   found[k] >= 0 ? list + game::kLoadoutSlots +
                                       static_cast<uint32_t>(found[k]) * game::kLoadoutSlot
                                 : pager.state[k],
                   game::kLoadoutSlot);
            placed[k] = 1;
            put++;
            if (by > 1)
            {
                held[k] = 1;
                heldIn++;
            }
        }
    for (uint32_t t = 0; t < tails && count < game::kGameListMax; t++)
    {
        src[count] = tailSrc[t];
        memcpy(out[count++], tail[t], game::kLoadoutSlot);
    }

    if (follow)
    {
        if (noRow && !force)
        {
            if (!refitting)
                LOG_ONCE(
                    logs::kPage,
                    "page change (%s) held back: type %u is in hand and page %u leaves no free row for it "
                    "(the game's %u, %u parked in, %u of the page)",
                    why,
                    hand.type,
                    to + 1,
                    kept,
                    tails,
                    put);
            return -1;
        }
    }
    else
    {
        // the rows the game ties to a stratagem by their index: named by an in-hand record (which
        // is not waited for longer than kArmedHoldMs, in case it outlives the throw), and those
        // being called in, whose HUD row holds its state for 1.5 s after
        static ULONGLONG armedSince;
        // a record not waited for any more, while it names the same row
        static const uint8_t* stale;
        static int staleRow = -1;
        const uint8_t* record = nullptr;
        int armed = force ? -1 : hand::armedRow(&record);
        if (!force && record == nullptr)
            stale = nullptr;
        if (armed >= 0 && record == stale && armed == staleRow)
            armed = -1;
        else if (armed >= 0 && armedSince != 0 &&
                 GetTickCount64() - armedSince > hand::kArmedHoldMs)
        {
            LOG_ONCE(logs::kPage,
                     "page change (%s): row %d is still named in hand after %u ms; not waited for",
                     why,
                     armed + 1,
                     hand::kArmedHoldMs);
            stale = record;
            staleRow = armed;
            armed = -1;
        }
        for (uint32_t i = 0; i < n && !force; i++)
        {
            const uint8_t* e = list + game::kLoadoutSlots + i * game::kLoadoutSlot;
            int calling = callingIn(e, now);
            if ((!calling && static_cast<int>(i) != armed) ||
                (i < count && game::get32(out[i]) == game::get32(e)))
                continue;
            if (calling)
                armedSince = 0;
            else if (armedSince == 0)
                armedSince = GetTickCount64();
            // (the refit asks again every update: not logged)
            if (!refitting)
                LOG_ONCE(
                    logs::kPage,
                    "page change (%s) held back: type %u in row %u is %s (call-in ends in %d ms)",
                    why,
                    game::get32(e),
                    i + 1,
                    calling ? "being called in" : "in hand",
                    static_cast<int>((static_cast<int64_t>(game::get64(e + game::kEntryCallEnd)) -
                                      static_cast<int64_t>(now)) /
                                     1000));
            return -1;
        }
        armedSince = 0;
    }

    uint32_t oldType[game::kGameListMax];
    for (uint32_t i = 0; i < n; i++)
        oldType[i] = entryType(list, i);
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.shown[k] || pager.gone[k])
            continue;
        if (found[k] < 0)
        {
            if (n < game::kGameListMax)
                pager.gone[k] = 1; // used up
            else
                LOG_ONCE(
                    logs::kPage,
                    "pages: type %u lost its row in a full list; kept as it was at the last change",
                    game::get32(pager.state[k]));
            continue;
        }
        memcpy(pager.state[k],
               list + game::kLoadoutSlots + static_cast<uint32_t>(found[k]) * game::kLoadoutSlot,
               game::kLoadoutSlot);
    }
    memcpy(pager.shown, placed, sizeof pager.shown);
    for (uint32_t k = 0; k < pager.items; k++)
    {
        // in hand, or about to be used
        if (held[k] && want[k] != 4)
            pager.heldUntil[k] = ms + hand::kHeldGraceMs;
        if (held[k] && !pager.held[k])
            LOG_ONCE(logs::kHand,
                     "held: type %u of page %u stays in the list on page %u (%s)",
                     game::get32(pager.state[k]),
                     pager.perPage != 0 ? k / pager.perPage + 1 : 0,
                     to + 1,
                     want[k] == 2 ? "in hand" : "about to be used");
        if (!held[k] && pager.held[k] && !placed[k])
            LOG_ONCE(logs::kHand,
                     "held: type %u is done and out of the list again",
                     game::get32(pager.state[k]));
    }
    memcpy(pager.held, held, sizeof pager.held);
    // the parked entries, the same way: one in the list keeps its state from there, in or out
    uint32_t parkedNow = 0;
    for (uint32_t c = 0; c < pager.parks; c++)
    {
        if (pager.parkGone[c])
            continue;
        uint32_t type = game::get32(pager.parkState[c]);
        if (parkRow[c] >= 0)
            memcpy(pager.parkState[c],
                   list + game::kLoadoutSlots +
                       static_cast<uint32_t>(parkRow[c]) * game::kLoadoutSlot,
                   game::kLoadoutSlot);
        else if (parking::usedUp(c, parkRow, n))
        {
            pager.parkGone[c] = 1;
            LOG_ONCE(logs::kPark, "parking: type %u left the list (used up); not put back", type);
            continue;
        }
        else if (pager.parkIn[c])
            LOG_ONCE(
                logs::kPark,
                "parking: type %u lost its row in a full list; kept as it was at the last change",
                type);
        if (inTail[c] != (parkRow[c] >= 0))
            LOG_ONCE(logs::kPark,
                     "parking: type %u %s (page %u of %u, %u picks in, list %u -> %u)",
                     type,
                     inTail[c] ? "can be used: in the list" : "can't be used now: out of the list",
                     to + 1,
                     pager.pages,
                     put,
                     n,
                     count);
        pager.parkIn[c] = inTail[c];
        if (!inTail[c])
            parkedNow++;
    }
    uint8_t* slots = list + game::kLoadoutSlots;
    memcpy(slots, out, static_cast<size_t>(count) * game::kLoadoutSlot);
    if (count < n)
        memset(slots + count * game::kLoadoutSlot,
               0,
               static_cast<size_t>(n - count) * game::kLoadoutSlot);
    game::put32(list + game::kLoadoutCount, count);
    pager.page = to;

    // the rows that show another entry now must not keep the flash of the one before
    LONG changed = 0;
    for (uint32_t i = 0; i < game::kGameListMax; i++)
        if ((i < count ? game::get32(out[i]) : 0) != (i < n ? oldType[i] : 0))
            changed |= static_cast<LONG>(1) << i;
    if (changed != 0)
    {
        InterlockedExchange64(&flashUntil, static_cast<LONG64>(ms + kFlashLiveMs));
        InterlockedOr(&flashRows, changed);
    }
    if (inHand)
    {
        uint32_t j = 0;
        while (j < count && src[j] != static_cast<int>(hand.row))
            j++;
        if (j == count)
            LOG_ONCE(logs::kHand,
                     "in hand: type %u's entry (row %u) is out of the list after this change (%s)",
                     hand.type,
                     hand.row + 1,
                     why);
        else if (j != hand.row)
            hand::move(hand.type, hand.row, j, count, why);
    }
    if (parkRefit)
        return 1; // the same page, around a parked entry: its own lines above
    LOG_ONCE(
        logs::kPage,
        "page %u of %u (%s): %u picks in (%u held from other pages), the game's %u kept, %u parked, list "
        "%u -> %u",
        to + 1,
        pager.pages,
        why,
        put,
        heldIn,
        kept,
        parkedNow,
        n,
        count);
    if (now != 0)
        viewUntil = now + 8000000ull;
    return 1;
}

// Before a loadout goes to the mission, the game's systems add their entries: the mission's
// stratagems in front of the picks, linked ones (Eagle Rearm) and others after. Over 16 in all, the
// picks past the first page come out of the record into the pages. Without room for a page of at
// least game::kMinPage, the last picks are left out instead.
void augmentHook(uint8_t* record)
{
    uint32_t picks = record != nullptr ? game::get32(record + game::kLoadoutCount) : 0;
    if (record == nullptr || picks > game::kMaxSlots)
    {
        original::augment(record);
        // not a loadout of this mod's: its first 16 at most go on (the player history takes no
        // more)
        uint32_t now = record != nullptr ? game::get32(record + game::kLoadoutCount) : 0;
        if (now > game::kGameListMax && now <= game::kLoadoutMax)
        {
            memset(record + game::kLoadoutSlots + game::kGameListMax * game::kLoadoutSlot,
                   0,
                   static_cast<size_t>(now - game::kGameListMax) * game::kLoadoutSlot);
            game::put32(record + game::kLoadoutCount, game::kGameListMax);
            LOG_ONCE(logs::kGuard,
                     "record %p: %u entries after the game's additions; it keeps its first 16",
                     static_cast<void*>(record),
                     now);
        }
        return;
    }
    uint32_t pickTypes[game::kMaxSlots];
    for (uint32_t j = 0; j < picks; j++)
        pickTypes[j] = entryType(record, j);
    original::augment(record);
    uint32_t after = game::get32(record + game::kLoadoutCount);
    if (after > game::kLoadoutMax)
        return;

    int pickOf[game::kLoadoutMax]; // the entry's pick index, or -1 for the game's
    uint32_t matched = 0;
    for (uint32_t i = 0; i < after; i++)
    {
        pickOf[i] = -1;
        if (matched < picks && entryType(record, i) == pickTypes[matched])
            pickOf[i] = static_cast<int>(matched++);
    }
    uint32_t added = after - matched;
    if (after <= game::kGameListMax)
    {
        // Every caller applies a loadout to the mission (ready-up, the game's rebuilds). One that
        // fits goes as it is, in one page; the pages start during the mission if other mods add
        // theirs to the list (fit).
        pager.active = 0;
        if (picks == 0 || matched != picks || added > game::kGameListMax)
            return;
        memset(&pager, 0, sizeof pager);
        pager.picks = pager.items = pager.inRecord = picks;
        pager.perPage = game::kGameListMax - added > game::kListSpare
                            ? game::kGameListMax - added - game::kListSpare
                            : 1;
        // they are all in the list until fit counts
        if (pager.perPage < picks)
            pager.perPage = picks;
        pager.pages = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + game::kLoadoutSlots + i * game::kLoadoutSlot;
            if (pickOf[i] < 0)
            {
                pager.fixedTypes[pager.fixed++] = game::get32(e);
                continue;
            }
            memcpy(pager.fresh[pickOf[i]], e, game::kLoadoutSlot);
            memcpy(pager.state[pickOf[i]], e, game::kLoadoutSlot);
            pager.shown[pickOf[i]] = 1;
        }
        pager.active = 1;
        LOG_ONCE(logs::kPage,
                 "record %p: %u picks and %u the game added: %u in all, one page",
                 static_cast<void*>(record),
                 picks,
                 added,
                 after);
        return;
    }
    char addedList[game::kLoadoutMax * 12] = "";
    for (uint32_t i = 0; i < after; i++)
        if (pickOf[i] < 0 && lstrlenA(addedList) + 12 < static_cast<int>(sizeof addedList))
        {
            char one[12];
            wsprintfA(one, addedList[0] ? " %u" : "%u", entryType(record, i));
            lstrcatA(addedList, one);
        }

    // Parks the game's entries the player can't use yet (see "parking"), unless that leaves no room
    // for a page.
    uint8_t park[game::kLoadoutMax] = {0};
    uint32_t parks = 0;
    char parkedList[game::kGameListMax * 12] = "";
    if (parkOk && matched == picks && added >= game::kParkFrom)
        for (uint32_t i = 0; i < after && parks < game::kGameListMax; i++)
        {
            uint32_t type = entryType(record, i);
            uint32_t j = 0;
            if (pickOf[i] >= 0 || !parking::parkable(type))
                continue;
            while (j < i && !(park[j] && entryType(record, j) == type))
                j++;
            if (j < i)
                continue; // a second entry of a type stays
            park[i] = 1;
            parks++;
            char one[12];
            wsprintfA(one, parkedList[0] ? " %u" : "%u", type);
            lstrcatA(parkedList, one);
        }
    if (parkOk && matched == picks && added >= game::kParkFrom)
    {
        // what the choice was made from: each of the game's entries with its info row's loadout
        // flags (+128) and the kind of area it is tied to (+124, which rva::kAvailable looks the
        // player up in)
        char infoList[game::kLoadoutMax * 28] = "";
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* info =
                pickOf[i] < 0 ? game::stratagemInfo(entryType(record, i)) : nullptr;
            if (info == nullptr || lstrlenA(infoList) + 28 >= static_cast<int>(sizeof infoList))
                continue;
            char one[28];
            wsprintfA(one,
                      " %u:%X:%u%s",
                      entryType(record, i),
                      game::get32(info + game::kInfoFlags),
                      game::get32(info + 124u),
                      park[i] ? "p" : "");
            lstrcatA(infoList, one);
        }
        LOG_ONCE(logs::kPark,
                 "parking: the game's entries, type:flags:area (p: can be parked):%s",
                 infoList);
    }
    if (parks != 0 && added - parks + game::kListSpare + game::kMinPage > game::kGameListMax)
    {
        memset(park, 0, sizeof park);
        parks = 0;
    }
    uint32_t stay = added - parks;

    uint8_t out[game::kGameListMax][game::kLoadoutSlot];
    uint32_t count = 0;
    if (matched == picks && stay + game::kListSpare + game::kMinPage <= game::kGameListMax)
    {
        memset(&pager, 0, sizeof pager);
        pager.picks = pager.items = picks;
        pager.perPage = game::kGameListMax - game::kListSpare - stay;
        pager.inRecord = picks < pager.perPage ? picks : pager.perPage;
        pager.pages = (picks + pager.perPage - 1) / pager.perPage;
        pager.paged = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + game::kLoadoutSlots + i * game::kLoadoutSlot;
            if (park[i])
            {
                memcpy(pager.parkFresh[pager.parks], e, game::kLoadoutSlot);
                memcpy(pager.parkState[pager.parks++], e, game::kLoadoutSlot);
                continue;
            }
            if (pickOf[i] < 0 && pager.fixed < game::kGameListMax)
                pager.fixedTypes[pager.fixed++] = game::get32(e);
            if (pickOf[i] >= 0)
            {
                memcpy(pager.fresh[pickOf[i]], e, game::kLoadoutSlot);
                memcpy(pager.state[pickOf[i]], e, game::kLoadoutSlot);
                if (static_cast<uint32_t>(pickOf[i]) >= pager.perPage)
                    continue;
                pager.shown[pickOf[i]] = 1;
            }
            memcpy(out[count++], e, game::kLoadoutSlot);
        }
        pager.active = 1;
        LOG_ONCE(
            logs::kPage,
            "record %p: %u picks and %u the game added (types %s): %u pages of %u picks (local player "
            "id %llu)",
            static_cast<void*>(record),
            picks,
            added,
            addedList,
            pager.pages,
            pager.perPage,
            static_cast<unsigned long long>(game::localPeer()));
        if (parks != 0)
            LOG_ONCE(
                logs::kPark,
                "parking: %u of the game's %u entries are out of the list until they can be used (types "
                "%s); %u stay",
                parks,
                added,
                parkedList,
                stay);
    }
    else
    {
        // drop the last picks (past the game's four) until it fits, then the end
        uint32_t over = after - game::kGameListMax;
        uint32_t dropped = 0;
        for (uint32_t i = after; i-- > 0 && dropped < over;)
            if (pickOf[i] >= static_cast<int>(game::kGameSlots))
            {
                pickOf[i] = -2;
                dropped++;
            }
        for (uint32_t i = 0; i < after && count < game::kGameListMax; i++)
            if (pickOf[i] != -2)
                memcpy(out[count++],
                       record + game::kLoadoutSlots + i * game::kLoadoutSlot,
                       game::kLoadoutSlot);
        LOG_ONCE(
            logs::kGuard,
            "record %p: %u picks (%u found again) and %u the game added (types %s): no room for pages; "
            "left out: %u extra pick(s), %u kept",
            static_cast<void*>(record),
            picks,
            matched,
            added,
            addedList,
            dropped,
            count);
    }
    memcpy(record + game::kLoadoutSlots, out, static_cast<size_t>(count) * game::kLoadoutSlot);
    memset(record + game::kLoadoutSlots + count * game::kLoadoutSlot,
           0,
           static_cast<size_t>(after - count) * game::kLoadoutSlot);
    game::put32(record + game::kLoadoutCount, count);
}

// A reset of the local player's list (its count drops; the game fills it again from the record
// after) starts the
// pages over too: fresh uses and cooldowns, page 1, which is what the record holds.
uint64_t resetHook(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group)
{
    const uint8_t* list = pager.active ? localList() : nullptr;
    uint32_t before = list != nullptr ? game::get32(list + game::kLoadoutCount) : 0;
    uint64_t result = original::reset(unused, peer, preset, group);
    if (list != nullptr && game::get32(list + game::kLoadoutCount) < before)
    {
        memcpy(pager.state, pager.fresh, sizeof pager.state);
        memset(pager.gone, 0, sizeof pager.gone);
        pager.page = 0;
        // the entries taken in are not in the record: they go, and whoever added them adds them
        // again or not
        pager.items = pager.picks;
        if (pager.inRecord != 0)
        {
            pager.perPage = pager.inRecord;
            pager.pages = (pager.picks + pager.perPage - 1) / pager.perPage;
        }
        for (uint32_t k = 0; k < kMaxItems; k++)
            pager.shown[k] = k < pager.inRecord;
        memset(pager.held, 0, sizeof pager.held);
        memset(pager.heldUntil, 0, sizeof pager.heldUntil);
        memset(pager.rearm, 0, sizeof pager.rearm);
        // the parked entries are not in the record either: all out again, as at ready-up
        memcpy(pager.parkState, pager.parkFresh, sizeof pager.parkState);
        memset(pager.parkIn, 0, sizeof pager.parkIn);
        memset(pager.parkGone, 0, sizeof pager.parkGone);
        memset(pager.parkRearm, 0, sizeof pager.parkRearm);
        for (uint32_t c = 0; c < game::kGameListMax; c++)
            pager.parkWant[c] = 0;
        LOG_ONCE(logs::kPage,
                 "pages: the local list was reset (%u before); back to page 1",
                 before);
    }
    return result;
}

// After a mission the lobby takes each player's loadout back from their in-mission list: the local
// one gets all its picks again (not the page shown plus the game's own), so the loadout screen and
// the profile keep every slot.
uint8_t* copyLoadoutHook(uint64_t unused, uint8_t* out, uint64_t peer)
{
    uint8_t* result = original::copyLoadout(unused, out, peer);
    if (!pager.active || !pager.paged || out == nullptr || out[0] == 0 || peer != game::localPeer())
        return result;
    uint8_t* record = out + 8;
    uint32_t n = game::get32(record + game::kLoadoutCount);
    if (n > game::kLoadoutMax)
        return result;
    for (uint32_t k = 0; k < pager.picks; k++)
        memcpy(record + game::kLoadoutSlots + k * game::kLoadoutSlot,
               pager.fresh[k],
               game::kLoadoutSlot);
    if (n > pager.picks)
        memset(record + game::kLoadoutSlots + pager.picks * game::kLoadoutSlot,
               0,
               static_cast<size_t>(n - pager.picks) * game::kLoadoutSlot);
    game::put32(record + game::kLoadoutCount, pager.picks);
    // the game copies it often during a mission too (lookups by type: every pick is there, with its
    // fresh uses)
    LOG_ONCE(logs::kCopy,
             "loadout copied from the mission: %u entries there, the %u picks put in its place",
             n,
             pager.picks);
    return result;
}

// The mission's packages are requested for the list's types when it loads: with every page in the
// list for that moment, all of them load (and the copy the release walks later holds them all).
void loadAssetsHook(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra)
{
    uint8_t* list = entry != nullptr ? entry + game::kHistoryList : nullptr;
    if (list == nullptr || !pager.active || game::get64(entry) != game::localPeer())
    {
        original::loadAssets(entry, stage, ack, by, extra);
        return;
    }
    uint32_t n = game::get32(list + game::kLoadoutCount);
    uint32_t count = n;
    if (n > game::kGameListMax)
    {
        original::loadAssets(entry, stage, ack, by, extra);
        return;
    }
    for (uint32_t k = 0; k < pager.items && count < game::kHistoryMax; k++)
    {
        if (pager.gone[k] || pager.shown[k])
            continue;
        memcpy(list + game::kLoadoutSlots + count++ * game::kLoadoutSlot,
               pager.state[k],
               game::kLoadoutSlot);
    }
    for (uint32_t c = 0; c < pager.parks && count < game::kHistoryMax; c++)
    {
        if (pager.parkGone[c] || pager.parkIn[c])
            continue;
        memcpy(list + game::kLoadoutSlots + count++ * game::kLoadoutSlot,
               pager.parkState[c],
               game::kLoadoutSlot);
    }
    game::put32(list + game::kLoadoutCount, count);
    original::loadAssets(entry, stage, ack, by, extra);
    memset(list + game::kLoadoutSlots + n * game::kLoadoutSlot,
           0,
           static_cast<size_t>(count - n) * game::kLoadoutSlot);
    game::put32(list + game::kLoadoutCount, n);
    LOG_ONCE(logs::kPage,
             "player history load (stage %u): %u in the list, %u from the other pages with it",
             stage,
             n,
             count - n);
}

} // namespace pages

namespace hand
{

// Puts item k in the list as a held entry, the page as it is: 1 when it is there after.
int bring(uint32_t k, const char* why)
{
    if (!following())
        return 0;
    bringItem = static_cast<int>(k);
    int changed = pages::switchTo(pager.page, why, 1);
    bringItem = -1;
    return changed > 0 && pager.shown[k];
}

uint64_t activateHook(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    uint8_t* list = pager.active && armed != nullptr && peer == game::localPeer()
                        ? pages::localList()
                        : nullptr;
    if (list == nullptr)
        return callActivate(unused, peer, armed, where, flag);
    uint32_t type = armed[0];
    uint32_t slot = armed[1];
    uint32_t n = game::get32(list + game::kLoadoutCount);
    const uint8_t* record;
    int inHand = armedRow(&record);
    LOG_ONCE(logs::kHand,
             "activation: type %u, slot %u (now type %u there), page %u, in-hand record's row %d",
             type,
             slot + 1,
             slot < n && slot < game::kGameListMax ? pages::entryType(list, slot) : 0,
             pager.page + 1,
             inHand + 1);
    if (n > game::kGameListMax || (slot < n && pages::entryType(list, slot) == type))
        return callActivate(unused, peer, armed, where, flag);

    uint32_t i = 0;
    while (i < n && pages::entryType(list, i) != type)
        i++;
    if (i == n)
        pages::fit(list);
    if (i == n)
        for (uint32_t k = 0; k < pager.items; k++)
            if (!pager.gone[k] && game::get32(pager.state[k]) == type && !pager.shown[k])
            {
                if (bring(k, "a stratagem landing") ||
                    pages::switchTo(k / pager.perPage, "a stratagem in hand", 1) > 0)
                {
                    n = game::get32(list + game::kLoadoutCount);
                    for (i = 0; i < n && pages::entryType(list, i) != type; i++)
                    {
                    }
                }
                break;
            }
    if (i >= n)
        for (uint32_t c = 0; c < pager.parks; c++)
            if (!pager.parkGone[c] && game::get32(pager.parkState[c]) == type)
            {
                // in hand since before it was parked: back in the list for its use (label::parkAsk
                // parks it again after)
                pager.parkWant[c] = 1;
                if (pages::switchTo(pager.page, "a parked stratagem in hand", 1) > 0)
                {
                    n = game::get32(list + game::kLoadoutCount);
                    for (i = 0; i < n && pages::entryType(list, i) != type; i++)
                    {
                    }
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(logs::kHand,
                 "activation: type %u (slot %u) is in no page; left to the game",
                 type,
                 slot + 1);
        return callActivate(unused, peer, armed, where, flag);
    }
    LOG_ONCE(logs::kHand, "activation: type %u was slot %u, now %u", type, slot + 1, i + 1);
    armed[1] = i;
    uint64_t result = callActivate(unused, peer, armed, where, flag);
    armed[1] = slot;
    return result;
}

// The same for a thrown stratagem that ends without being activated: the game stamps the time on
// the entry in the ball's slot and the HUD row shows it for 2 s. The local player's ball is told by
// the player's u32 id, known from the in-hand record's twin once a stratagem has been in hand (any
// ball that ends was).
void ballEndedHook(uint64_t unused, uint32_t player, uint32_t* ball)
{
    uint8_t* list = pager.active && ball != nullptr && localPlayer != 0 && player == localPlayer
                        ? pages::localList()
                        : nullptr;
    uint32_t n = list != nullptr ? game::get32(list + game::kLoadoutCount) : 0;
    if (list == nullptr || n > game::kGameListMax)
    {
        original::ballEnded(unused, player, ball);
        return;
    }
    uint32_t type = ball[0];
    uint32_t slot = ball[1];
    uint32_t i = 0;
    LOG_ONCE(
        logs::kHand,
        "a thrown stratagem ended without an activation: type %u, slot %u (now type %u there), page %u",
        type,
        slot + 1,
        slot < n ? pages::entryType(list, slot) : 0,
        pager.page + 1);
    if (slot < n && pages::entryType(list, slot) == type)
    {
        original::ballEnded(unused, player, ball);
        return;
    }
    while (i < n && pages::entryType(list, i) != type)
        i++;
    if (i == n)
        for (uint32_t k = 0; k < pager.items; k++)
            if (!pager.gone[k] && game::get32(pager.state[k]) == type && !pager.shown[k])
            {
                if (bring(k, "a thrown stratagem that ended"))
                {
                    n = game::get32(list + game::kLoadoutCount);
                    for (i = 0; i < n && pages::entryType(list, i) != type; i++)
                    {
                    }
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(logs::kHand,
                 "a thrown stratagem ended: type %u (slot %u) is not in the list; left to the game",
                 type,
                 slot + 1);
        original::ballEnded(unused, player, ball);
        return;
    }
    LOG_ONCE(logs::kHand,
             "a thrown stratagem ended: type %u was slot %u, now %u",
             type,
             slot + 1,
             i + 1);
    ball[1] = i;
    original::ballEnded(unused, player, ball);
    ball[1] = slot;
}

} // namespace hand

namespace pages
{

void listOpenHook(uint8_t* hud, uint8_t open)
{
    original::listOpen(hud, open);
    listIsOpen = hud != nullptr && hud[game::kHudListOpen] != 0;
}

} // namespace pages
