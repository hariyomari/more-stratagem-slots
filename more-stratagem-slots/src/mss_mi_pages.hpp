#pragma once

#include "mss.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"

namespace pages
{

constexpr auto kMaxItems = game::kMaxSlots + game::kGameListMax;
struct Pager
{
    int active;     // a loadout's picks went to the mission and were found again in its record
    int paged;      // its list has been in pages (more than one page, or an entry taken in)
    uint32_t picks; // items 0..picks-1
    uint32_t items; // the picks, then the entries taken in during the mission (page_added)
    uint32_t perPage;
    uint32_t pages;
    uint32_t page;
    uint32_t inRecord; // the picks the record went to the mission with (page 1 at ready-up)
    int checked; // those picks were seen in the local player's list (the record was this player's)
    // the game's entries at ready-up, on every page
    uint32_t fixedTypes[game::kGameListMax];
    uint32_t fixed;
    // each item's entry at ready-up (or when it was taken in)
    uint8_t fresh[kMaxItems][game::kLoadoutSlot];
    // its entry now, or as of the last page change while it is in the list
    uint8_t state[kMaxItems][game::kLoadoutSlot];
    uint8_t gone[kMaxItems];  // used up during the mission, not put back
    uint8_t shown[kMaxItems]; // put in the list by the last page change (or at ready-up)
    uint8_t held[kMaxItems];  // ... though not on the page shown (see "the stratagem in hand")
    // GetTickCount64, a held item stays at least until then after it left the hand
    uint64_t heldUntil[kMaxItems];
    // spent, and its uses come back when its cooldown ends (see "uses that rearm")
    uint8_t rearm[kMaxItems];
    // parking: the game's entries taken out of the record at ready-up, each in the list only while
    // it can be used
    uint32_t parks;
    uint8_t parkFresh[game::kGameListMax][game::kLoadoutSlot]; // its entry at ready-up
    // its entry now (in the list: as of the last change)
    uint8_t parkState[game::kGameListMax][game::kLoadoutSlot];
    uint8_t parkIn[game::kGameListMax];    // put in the list by the last change
    uint8_t parkGone[game::kGameListMax];  // used up during the mission
    uint8_t parkRearm[game::kGameListMax]; // as rearm, for a parked entry
    // the game would show it now (label::parkAsk, in the HUD list's update)
    volatile uint8_t parkWant[game::kGameListMax];
};

} // namespace pages

namespace globals
{

extern pages::Pager pager;
extern int listIsOpen;
extern int refitting;
extern int parkRefit;
extern volatile LONG inMission;

} // namespace globals

namespace pages
{

inline uint32_t entryType(const uint8_t* list, uint32_t i)
{
    return game::get32(list + game::kLoadoutSlots + i * game::kLoadoutSlot);
}

} // namespace pages

namespace game
{

uint64_t localPeer();

} // namespace game

namespace pages
{

uint8_t* localList();

inline uint32_t firstOf(uint32_t page)
{
    return page * globals::pager.perPage;
}

uint32_t endOf(uint32_t page);
int selectable(uint32_t type);

} // namespace pages
