#pragma once

#include "mss.hpp"
#include "mss_settings.hpp"

namespace menu
{

void publish();
int take(settings::Settings* out);
void add(const HfApi* api, HfMod* mod);

} // namespace menu
