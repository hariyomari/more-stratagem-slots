// ---- parking ------------------------------------------------------------------------------------
#include "mss_mi_parking.hpp"

#include "mss_game.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_state.hpp"

using globals::eaglesOk;
using globals::hfGame;
using globals::pageAdded;
using globals::pager;

namespace
{

// after a call-in ends its row flashes 1.5 s ("activating")
constexpr uint64_t kCallHoldUs = 2000000ull;

} // namespace

namespace parking
{

// A mission with many objectives (HellForge's level 11 is two missions in one) starts with all its
// objectives' stratagems in the list: 11 of the game's own entries, and so 5 rows for the picks.
// The game shows and takes such an entry only where it can be used (rva::kAvailable: in its
// objective's area, mostly), and never adds or removes it. So, from game::kParkFrom entries of the
// game's on, those are parked: taken out of the record at ready-up and kept here with their state,
// like a pick on another page. The HUD list's update asks the game about each (label::parkAsk). One
// that can be used goes back in the list after the page's picks, so no pick's row moves, and out
// again when it can't.
//
// Never parked: what a loadout can hold (a level's own stratagem, like level 11's FRV), and the
// entries the game finds by type by itself or that the player expects on every page:
int parkable(uint32_t type)
{
    switch (type)
    {
        case 124u: // Reinforce
        case 123u: // (its other kind: 0x66A1440 knows both)
        case 145u: // SOS Beacon
        case 33u:  // Resupply
        case 128u: // Upload Discovery
        case 49u:  // Eagle Rearm: the game starts it by itself when the Eagles are spent
            return 0;
    }
    return game::stratagemInfo(type) != nullptr && !pages::selectable(type);
}

// Sets row[c] to each parked entry's row in the list, or -1, and marks that row taken. Returns how
// many are in.
uint32_t findRows(const uint8_t* list, uint32_t n, uint8_t* taken, int* row)
{
    uint32_t in = 0;
    for (uint32_t c = 0; c < pager.parks; c++)
    {
        row[c] = -1;
        if (pager.parkGone[c])
            continue;
        uint32_t type = game::get32(pager.parkState[c]);
        uint32_t i = 0;
        while (i < n && (taken[i] ||
                         game::get32(list + game::kLoadoutSlots + i * game::kLoadoutSlot) != type))
            i++;
        if (i == n)
            continue;
        taken[i] = 1;
        row[c] = static_cast<int>(i);
        in++;
    }
    return in;
}

// A parked entry is not where the game would have it now (in the list or out of it).
int pending()
{
    for (uint32_t c = 0; c < pager.parks; c++)
        if (!pager.parkGone[c] && (pager.parkWant[c] != 0) != (pager.parkIn[c] != 0))
            return 1;
    return 0;
}

} // namespace parking

namespace pages
{

// Counts the pages again from the list as it is now. With page_added, a loadout stratagem added
// since ready-up (by the mission or another mod) becomes an item after the picks. Anything else
// added stays on every page. A page is as many items as fit beside the entries that stay, less
// game::kListSpare rows left free for the next addition. Returns the page's items in the list,
// without those held from another page.
uint32_t fit(const uint8_t* list)
{
    uint32_t n = game::get32(list + game::kLoadoutCount);
    if (n > game::kGameListMax || pager.perPage == 0)
        return 0;
    uint8_t taken[game::kGameListMax] = {0};
    uint32_t ours = 0;
    uint32_t held = 0;
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.shown[k] || pager.gone[k])
            continue;
        uint32_t type = game::get32(pager.state[k]);
        uint32_t i = 0;
        while (i < n && (taken[i] ||
                         game::get32(list + game::kLoadoutSlots + i * game::kLoadoutSlot) != type))
            i++;
        if (i == n)
            continue;
        taken[i] = 1;
        ours++;
        if (pager.held[k])
            held++;
    }
    // the parked entries the game would show now get rows whether they are in yet or not
    int parkRow[game::kGameListMax];
    uint32_t parkedIn = parking::findRows(list, n, taken, parkRow);
    uint32_t wanted = 0;
    for (uint32_t c = 0; c < pager.parks; c++)
        if (!pager.parkGone[c] && pager.parkWant[c] && !parking::usedUp(c, parkRow, n))
            wanted++;
    uint32_t fixedTypes[game::kGameListMax];
    memcpy(fixedTypes, pager.fixedTypes, sizeof fixedTypes);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i])
            continue;
        const uint8_t* e = list + game::kLoadoutSlots + i * game::kLoadoutSlot;
        uint32_t type = game::get32(e);
        uint32_t j = 0;
        uint32_t k = 0;
        while (j < pager.fixed && fixedTypes[j] != type)
            j++;
        if (j < pager.fixed)
        {
            fixedTypes[j] = 0xFFFFFFFFu;
            continue;
        }
        pager.paged = 1; // something was added, so from here on the pages leave rows free
        if (!pageAdded || !selectable(type))
            continue;
        // an item out of the list and added again (P.S.S. after a change of players) is that item,
        // else a new one
        while (k < pager.items &&
               (pager.shown[k] || pager.gone[k] || game::get32(pager.state[k]) != type))
            k++;
        if (k == pager.items)
        {
            if (pager.items >= kMaxItems)
                continue;
            pager.items++;
            memcpy(pager.fresh[k], e, game::kLoadoutSlot);
            pager.gone[k] = 0;
            LOG_ONCE(
                logs::kPage,
                "pages: type %u in row %u was added to the list: item %u, in the pages after the picks",
                type,
                i + 1,
                k + 1);
        }
        memcpy(pager.state[k], e, game::kLoadoutSlot);
        pager.shown[k] = 1;
        taken[i] = 1;
        ours++;
        pager.paged = 1;
    }
    uint32_t others = n - ours - parkedIn;
    uint32_t room = game::kGameListMax - others;
    // a loadout that fits and has had nothing added keeps its one page, with whatever rows are free
    uint32_t spare = pager.paged ? game::kListSpare : 0;
    // the parked entries shown take the free rows first, then the page's
    if (wanted > spare)
        spare = wanted;
    uint32_t per = room > spare ? room - spare : 1;
    uint32_t pages = (pager.items + per - 1) / per;
    if (pages == 0)
        pages = 1;
    if (per != pager.perPage || pages != pager.pages)
    {
        uint32_t first = firstOf(pager.page);
        LOG_ONCE(
            logs::kPage,
            "pages: %u entries stay on every page, %u items: %u pages of %u now (%u of %u before)",
            others,
            pager.items,
            pages,
            per,
            pager.pages,
            pager.perPage);
        pager.perPage = per;
        pager.pages = pages;
        pager.page = first / per;
        if (pager.page >= pages)
            pager.page = pages - 1;
    }
    if (pages >= 2)
        pager.paged = 1;
    return ours - held;
}

} // namespace pages

namespace globals
{

uint64_t viewUntil; // the HUD rows are logged until then, after a page change

} // namespace globals

namespace game
{

// The game's clock, or 0 (without the Eagles' code, which checks where it is read).
uint64_t clockNow()
{
    if (!eaglesOk)
        return 0;
    const uint8_t* clock = *reinterpret_cast<const uint8_t* const*>(hfGame + rva::kGClock);
    return clock != nullptr ? get64(clock + 0x18) : 0;
}

} // namespace game

namespace pages
{

// Being called in, or its row still flashing after: its row must keep showing it.
int callingIn(const uint8_t* entry, uint64_t now)
{
    uint64_t end = game::get64(entry + game::kEntryCallEnd);
    return now != 0 && end != 0 && now < end + kCallHoldUs;
}

} // namespace pages

namespace hand
{

// The local player's list row named by the game's in-hand records (rva::kArmedQuery), or -1.
int armedRow(const uint8_t** record)
{
    *record = nullptr;
    if (!eaglesOk)
        return -1;
    const uint8_t* system = *reinterpret_cast<const uint8_t* const*>(hfGame + rva::kGArmed);
    if (system == nullptr)
        return -1;
    uint32_t n = game::get32(system + kArmedCount);
    const uint8_t* records = *reinterpret_cast<const uint8_t* const*>(system + kArmedRecords);
    uint64_t peer = game::localPeer();
    if (records == nullptr || peer == 0 || n > 1024)
        return -1;
    for (uint32_t i = 0; i < n; i++)
    {
        const uint8_t* r = records + static_cast<size_t>(i) * kArmedStride;
        uint32_t row = game::get32(r + 24);
        if (game::get64(r + 16) == peer && r[1] == 0 && row < game::kGameListMax)
        {
            *record = r;
            return static_cast<int>(row);
        }
    }
    return -1;
}

} // namespace hand
