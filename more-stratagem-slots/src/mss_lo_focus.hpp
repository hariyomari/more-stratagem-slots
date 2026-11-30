#pragma once
#include "mss.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"

namespace mss
{

void setState(uint8_t* widget, uint16_t bit, int on);
int isLocked(const uint8_t* widget);
void focusExtra(Panel* p, int k);
void focusStrip(Panel* p);
void unfocusExtra(Panel* p);
void syncFold(Panel* p);
void syncState(Panel* p);
void recount(Panel* p);
void toggleFold(Panel* p);

inline int isPressed(const uint8_t* input, uint64_t action)
{
    return input[32u * inputIndex(action) + kInputEntries] != 0;
}

inline const uint8_t* inputModes() { return *reinterpret_cast<const uint8_t* const*>(game + kRvaGInputMode); }

} // namespace mss
