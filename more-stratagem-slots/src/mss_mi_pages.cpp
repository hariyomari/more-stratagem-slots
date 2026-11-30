/* ---- pages ------------------------------------------------------------------------------------------------------- */
#include "mss_mi_pages.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_widgets.hpp"

namespace mss
{

/* The in-mission list never holds more than 16: the game's own entries (mission stratagems, linked ones like Eagle
 * Rearm, whatever it adds during the mission) stay in it, and the picks take turns in it a page at a time. A pick's
 * uses and cooldown live in its own entry, so a pick out of the list keeps them here (its cooldown is an end time: it
 * runs on). A stratagem in hand stays in the list through a page change (see "the stratagem in hand"). */

Pager g_pager;
int g_listIsOpen;
int g_refitting; /* the page change under way is the update's own, not the player's */
int g_parkRefit; /* ... and only for the parked entries: the page stays as it is */
volatile LONG g_inMission; /* gameTick saw the mission's state */

/* The local player's id, as PlayerHistory entries hold it at +0 (0: none). */
uint64_t localPeer()
{
    const uint8_t* network = *reinterpret_cast<const uint8_t* const*>(game + kRvaGNetwork);
    return network != nullptr ? get64(network + kNetworkLocalPeer) : 0;
}

/* The local player's in-mission list (the record layout), or nullptr. */
uint8_t* localList()
{
    uint8_t* history = *reinterpret_cast<uint8_t* const*>(game + kRvaGHistory);
    uint64_t peer = localPeer();
    if (history == nullptr || peer == 0) return nullptr;
    uint32_t n = get32(history + kHistoryCount);
    for (uint32_t i = 0; i < n && i < kHistoryMax; i++)
    {
        uint8_t* entry = history + static_cast<size_t>(i) * kHistoryStride;
        if (get64(entry) == peer) return entry + kHistoryList;
    }
    return nullptr;
}
uint32_t pageEnd(uint32_t page)
{
    uint32_t end = (page + 1) * g_pager.perPage;
    return end < g_pager.items ? end : g_pager.items;
}

/* A stratagem a player can put in a loadout: a stable id, and the flag the loadout's own refresh shows a type by. The
 * mission's own (Reinforce, Resupply, Eagle Rearm, objective stratagems) are not. */
constexpr uint32_t kInfoStable = 4u;
int selectable(uint32_t type)
{
    const uint8_t* info = stratagemInfo(type);
    return info != nullptr && get32(info + kInfoStable) != 0 && (get32(info + kInfoFlags) & 2) != 0;
}

} // namespace mss
