#pragma once
#include "mss.hpp"
#include "mss_game.hpp"
#include "mss_mi_pages.hpp"

namespace parking
{

int parkable(uint32_t type);
uint32_t findRows(const uint8_t* list, uint32_t n, uint8_t* taken, int* row);

/* A parked entry that was put in the list and is not there any more was used up, as a pick is. Not when the list was
 * full: then an entry appended since has its row (the game's appends write over row 16), and it is put back as it was
 * at the last change. */
inline int usedUp(uint32_t c, const int* row, uint32_t n)
{
    return globals::pager.parkIn[c] && row[c] < 0 && n < game::kGameListMax;
}

int pending();

} // namespace parking

namespace pages
{

uint32_t fit(const uint8_t* list);

} // namespace pages

namespace game
{

/* A list entry's fields past type (+0) and uses (+4): u64 times on the game's clock (microseconds). */
constexpr uint32_t kEntryUses = 4u;
constexpr uint32_t kEntryStart = 0x10u; /* its cooldown's start */
constexpr uint32_t kEntryCooldownEnd = 0x18u;
constexpr uint32_t kEntryCallEnd = 0x20u;    /* its call-in's end (set when it is used: now + the call-in time) */
constexpr uint32_t kTypeEagleRearm = 49u;
constexpr uint32_t kInfoLinked = 200u; /* u32: the type it brings along (an Eagle's is Eagle Rearm) */

} // namespace game

namespace globals
{

extern uint64_t viewUntil;

} // namespace globals

namespace game
{

uint64_t clockNow();

} // namespace game

namespace pages
{

int callingIn(const uint8_t* entry, uint64_t now);

} // namespace pages

namespace hand
{

constexpr uint32_t kArmedCount = 28u;
constexpr uint32_t kArmedRecords = 96u;
constexpr uint32_t kArmedStride = 40u;
constexpr uint32_t kArmedHoldMs = 10000u; /* a record that holds a page change longer than this is not waited for */

int armedRow(const uint8_t** record);

} // namespace hand
