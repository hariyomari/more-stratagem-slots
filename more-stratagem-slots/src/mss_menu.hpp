#pragma once
#include "mss.hpp"
#include "mss_settings.hpp"

namespace mss
{

void menuPublish();
int menuTake(Settings* out);
void menuKeyTick();
void addMenu(const HfApi* api, HfMod* mod);

} // namespace mss
