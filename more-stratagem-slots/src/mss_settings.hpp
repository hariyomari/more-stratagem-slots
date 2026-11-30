#pragma once

#include "mss.hpp"
#include "mss_schema.hpp"

namespace settings
{

inline uint32_t clamp(uint32_t v, uint32_t lo, uint32_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

} // namespace settings

namespace globals
{

extern settings::Settings own;
extern int oldFile;

} // namespace globals

namespace settings
{

void clampAll(Settings* s);
int write();
void load();

} // namespace settings
