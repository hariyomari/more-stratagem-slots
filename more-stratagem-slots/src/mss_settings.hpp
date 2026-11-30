#pragma once
#include "mss.hpp"
#include "mss_schema.hpp"

namespace mss
{

inline uint32_t clamp(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

extern Settings g_own;
extern int g_oldFile;

void clampSettings(Settings* s);
int writeSettings();
void loadSettings();

} // namespace mss
