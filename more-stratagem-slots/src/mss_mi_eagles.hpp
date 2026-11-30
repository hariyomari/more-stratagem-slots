#pragma once

#include "mss.hpp"

namespace eagles
{

void cooldownHook(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t setStart, float seconds);
void cooldownSystemsHook(uint64_t peer, uint32_t slot, uint8_t setStart, float seconds);
uint8_t eaglesSpentHook(uint8_t* unused, uint32_t player);
uint8_t eaglesUsedHook(uint8_t* unused, uint8_t* list);

} // namespace eagles
