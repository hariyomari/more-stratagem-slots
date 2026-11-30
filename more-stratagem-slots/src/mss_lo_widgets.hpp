#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

void fitPanel(Panel* p);
void placeSlots(Panel* p, int pickRow);
uint8_t* localCard(uint8_t* screen);
void syncPickLayout(uint8_t* screen);
Panel* readyPanel(uint8_t* panel, const char* how);
const uint8_t* stratagemInfo(uint32_t type);
uint32_t extraEntries(const uint8_t* loadout, uint32_t* index, uint32_t* countOut, uint32_t limit);

} // namespace mss
