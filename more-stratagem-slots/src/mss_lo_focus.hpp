#pragma once

#include "mss.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"

namespace focus
{

void setState(uint8_t* widget, uint16_t bit, int on);
int isLocked(const uint8_t* widget);
void setExtra(panels::Panel* p, int k);
void setStrip(panels::Panel* p);
void clear(panels::Panel* p);

} // namespace focus

namespace strip
{

void syncFold(panels::Panel* p);

} // namespace strip

namespace panels
{

void syncState(Panel* p);
void recount(Panel* p);

} // namespace panels

namespace strip
{

void toggleFold(panels::Panel* p);

} // namespace strip

namespace game
{

inline int isPressed(const uint8_t* input, uint64_t action)
{
    return input[32u * inputIndex(action) + kInputEntries] != 0;
}

inline const uint8_t* inputModes()
{
    return *reinterpret_cast<const uint8_t* const*>(globals::hfGame + rva::kGInputMode);
}

} // namespace game
