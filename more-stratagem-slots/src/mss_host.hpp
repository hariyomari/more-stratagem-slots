#pragma once
#include "mss.hpp"

namespace mss
{

constexpr uint32_t kSyncEveryMs = 250u;

extern int g_canShare;
extern int g_hostOn;
extern uint32_t g_hostSlots;
extern int g_hostLock;
extern uint32_t g_role;

void syncHost(void);

} // namespace mss
