#pragma once
#include "mss.hpp"

namespace mss
{

extern int g_labelOk;

void labelText(uint8_t* node, const char* text);
void listUpdateHook(uint8_t* list, float a, uint32_t b, float c);
int gameFocused(void);

} // namespace mss
