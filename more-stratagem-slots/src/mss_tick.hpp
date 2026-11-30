#pragma once
#include "mss.hpp"

namespace mss
{

extern int g_hookTried;
extern int g_hooked;

void gameTick(HfMod* mod, float dt, void* user);

} // namespace mss
