#pragma once

#include "mss.hpp"

namespace globals
{

extern int hookTried;
extern int hooked;

} // namespace globals

namespace entry
{

void gameTick();

} // namespace entry
