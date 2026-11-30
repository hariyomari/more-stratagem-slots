#pragma once

#include "mss.hpp"

namespace host
{

constexpr uint32_t kSyncEveryMs = 250u;

} // namespace host

namespace globals
{

extern int canShare;
extern int hostOn;
extern uint32_t hostSlots;
extern int hostLock;
extern uint32_t role;

} // namespace globals

namespace host
{

void sync();

} // namespace host
