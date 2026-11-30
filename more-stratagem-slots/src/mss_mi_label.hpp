#pragma once

#include "mss.hpp"

namespace globals
{

extern int labelOk;

} // namespace globals

namespace label
{

void setText(uint8_t* node, const char* text);
void listUpdateHook(uint8_t* list, float a, uint32_t b, float c);

} // namespace label
