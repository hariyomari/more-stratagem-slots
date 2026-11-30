#pragma once

#include "mss.hpp"

namespace globals
{

extern LONG codeState;
extern int hookTried;
extern int hooked;

} // namespace globals

namespace entry
{

// globals::codeState once entry's gameLoaded has ended. It is 0 before.
constexpr LONG kCodeOther = 1; // the game's code is not the code this mod knows
constexpr LONG kCodeKnown = 2;

void gameTick();

} // namespace entry
