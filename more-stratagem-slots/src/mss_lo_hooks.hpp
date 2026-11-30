#pragma once

#include "mss.hpp"

namespace loadout
{

uint32_t buildPanelHook(uint8_t* panel);
int localRecord(const uint8_t* loadout);
void refreshHook(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force);
void* commitHook(uint8_t* panel, uint8_t* loadout);
uint64_t setFocusHook(uint8_t* panel, uint32_t index);
uint64_t hoverHook(uint8_t* panel, uint64_t unused, uint8_t cursorOff);
uint64_t navHook(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t navOn);
double openPickerHook(uint8_t* screen, uint64_t unused);
uint8_t pickerInputHook(uint8_t* screen, uint64_t input);
void setSlotHook(uint8_t* card, uint32_t slot, uint32_t stable);
uint64_t closePickerHook(uint8_t* screen, uint64_t unused);

} // namespace loadout
