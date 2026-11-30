#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

Panel* findPanel(const uint8_t* panel);
Panel* addPanel(uint8_t* panel);

} // namespace mss
