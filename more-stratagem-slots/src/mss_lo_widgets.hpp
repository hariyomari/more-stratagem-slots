#pragma once

#include "mss.hpp"
#include "mss_state.hpp"

namespace panels
{

void fit(Panel* p);
void placeSlots(Panel* p, int pickRow);
uint8_t* localCard(uint8_t* screen);
void syncPickLayout(uint8_t* screen);
Panel* ready(uint8_t* panel, const char* how);

} // namespace panels

namespace game
{

const uint8_t* stratagemInfo(uint32_t type);

} // namespace game

namespace panels
{

uint32_t extraEntries(const uint8_t* loadout, uint32_t* index, uint32_t* countOut, uint32_t limit);

} // namespace panels
