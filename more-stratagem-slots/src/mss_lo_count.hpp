#pragma once

#include "mss.hpp"
#include "mss_state.hpp"

namespace globals
{

extern volatile LONG64 ctlWheelUntil;
extern volatile LONG ctlWheelSteps;
extern volatile LONG ctlEditing;
extern volatile LONG64 ctlEditSeen;
extern volatile LONG ctlClicked;

// Written by the mod's hook thread (mss_mi_wheel.cpp) and read on the game thread.
extern int keyboardOk;
extern SRWLOCK typedLock;
extern uint32_t typedKeys[16];
extern uint32_t typedHead;
extern uint32_t typedTail;

} // namespace globals

namespace control
{

void draw(panels::Panel* p);
void build(panels::Panel* p, uint64_t want, const char* how);
void editEnd(int keep);
void update(panels::Panel* p, uint8_t* cursor, uint8_t cursorOff);
int click(panels::Panel* p);

} // namespace control
