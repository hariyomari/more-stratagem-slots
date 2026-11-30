#pragma once

#include "mss.hpp"

namespace wheel
{

constexpr uint32_t kWheelLiveMs = 250u;

} // namespace wheel

namespace globals
{

extern volatile LONG64 wheelUntil;
extern volatile LONG wheelSteps;
extern HANDLE wheelThread;

} // namespace globals

namespace wheel
{

void start();
void stop();

} // namespace wheel
