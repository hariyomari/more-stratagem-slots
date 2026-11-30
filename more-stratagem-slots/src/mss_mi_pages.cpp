// ---- pages --------------------------------------------------------------------------------------
#include "mss_mi_pages.hpp"

#include "mss_game.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_state.hpp"

using globals::hfGame;
using globals::pager;
using pages::Pager;

namespace
{

// A stratagem a player can put in a loadout: a stable id, and the flag the loadout's own refresh
// shows a type by. The mission's own (Reinforce, Resupply, Eagle Rearm, objective stratagems) are
// not.
constexpr uint32_t kInfoStable = 4u;

} // namespace

namespace globals
{

// The in-mission list never holds more than 16: the game's own entries (mission stratagems, linked
// ones like Eagle Rearm, whatever it adds during the mission) stay in it, and the picks take turns
// in it a page at a time. A pick's uses and cooldown live in its own entry, so a pick out of the
// list keeps them here (its cooldown is an end time: it runs on). A stratagem in hand stays in the
// list through a page change (see "the stratagem in hand").

Pager pager;
int listIsOpen;
int refitting;           // the page change under way is the update's own, not the player's
int parkRefit;           // ... and only for the parked entries: the page stays as it is
volatile LONG inMission; // entry::gameTick saw the mission's state

} // namespace globals

namespace game
{

// The local player's id, as PlayerHistory entries hold it at +0 (0: none).
uint64_t localPeer()
{
    const uint8_t* network = *reinterpret_cast<const uint8_t* const*>(hfGame + rva::kGNetwork);
    return network != nullptr ? get64(network + kNetworkLocalPeer) : 0;
}

} // namespace game

namespace pages
{

// The local player's in-mission list (the record layout), or nullptr.
uint8_t* localList()
{
    uint8_t* history = *reinterpret_cast<uint8_t* const*>(hfGame + rva::kGHistory);
    uint64_t peer = game::localPeer();
    if (history == nullptr || peer == 0)
        return nullptr;
    uint32_t n = game::get32(history + game::kHistoryCount);
    for (uint32_t i = 0; i < n && i < game::kHistoryMax; i++)
    {
        uint8_t* entry = history + static_cast<size_t>(i) * game::kHistoryStride;
        if (game::get64(entry) == peer)
            return entry + game::kHistoryList;
    }
    return nullptr;
}
uint32_t endOf(uint32_t page)
{
    uint32_t end = (page + 1) * pager.perPage;
    return end < pager.items ? end : pager.items;
}
int selectable(uint32_t type)
{
    const uint8_t* info = game::stratagemInfo(type);
    return info != nullptr && game::get32(info + kInfoStable) != 0 &&
           (game::get32(info + game::kInfoFlags) & 2) != 0;
}

} // namespace pages
