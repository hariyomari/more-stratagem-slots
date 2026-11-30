#pragma once

#include "mss.hpp"
#include "mss_settings.hpp"

namespace menu
{

void publish();
int take(settings::Settings* out);
void add();

} // namespace menu
