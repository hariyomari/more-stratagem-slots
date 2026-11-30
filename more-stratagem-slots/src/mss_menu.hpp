#pragma once
#include "mss.hpp"
#include "mss_settings.hpp"

namespace mss
{

void menuPublish(void);
int menuTake(Settings* out);
void menuKeyTick(void);
void addMenu(const HfApi* api, HfMod* mod);

} // namespace mss
