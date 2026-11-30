#pragma once

#include "mss.hpp"
#include "mss_host.hpp"
#include "mss_settings.hpp"

namespace globals
{

extern int ticking;
extern int codeChecked;

} // namespace globals

namespace settings
{

int isInGame();
void enforce(int start);

// The count control is hidden while joined, since the host's count is everyone's, and locked during
// a mission.
inline int countHidden()
{
    return globals::role == HF_SESSION_JOINER;
}
inline int countLocked()
{
    return countHidden() || globals::hostOn || isInGame();
}
inline uint32_t ownSlots()
{
    return globals::own.slots;
}

int setCount(uint32_t slots);
void tick();

} // namespace settings
