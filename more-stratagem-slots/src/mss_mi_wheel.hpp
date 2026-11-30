#pragma once
#include "mss.hpp"

namespace mss
{

constexpr uint32_t kWheelLiveMs = 250u;

extern volatile LONG64 g_wheelUntil;
extern volatile LONG g_wheelSteps;
extern HANDLE g_wheelThread;

void startWheel(void);
void stopWheel(void);

} // namespace mss
