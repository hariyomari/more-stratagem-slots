#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

extern volatile LONG64 g_ctlWheelUntil;
extern volatile LONG g_ctlWheelSteps;
extern volatile LONG g_ctlEditing;
extern volatile LONG64 g_ctlEditSeen;
extern volatile LONG g_ctlClicked;

/* Written by the mod's hook thread (mss_mi_wheel.cpp) and read on the game thread. */
extern int g_keyboardOk;
extern SRWLOCK g_typedLock;
extern uint32_t g_typedKeys[16], g_typedHead, g_typedTail;

void ctlDraw(Panel* p);
void buildCtl(Panel* p, uint64_t want, const char* how);
void ctlEditEnd(int keep);
void ctlUpdate(Panel* p, uint8_t* cursor, uint8_t cursorOff);
int ctlClick(Panel* p);

} // namespace mss
