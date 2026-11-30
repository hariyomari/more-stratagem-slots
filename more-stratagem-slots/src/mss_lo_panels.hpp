#pragma once

#include "mss.hpp"
#include "mss_state.hpp"

namespace panels
{

Panel* find(const uint8_t* panel);
Panel* add(uint8_t* panel);

} // namespace panels
