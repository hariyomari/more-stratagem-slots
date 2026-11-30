#pragma once
#include "mss.hpp"
#include "mss_settings.hpp"
#include "mss_host.hpp"

namespace mss
{

extern int g_ticking;
extern int g_codeChecked;
extern volatile LONG g_inGame;

int isInGame(void);
void applySettings(int start);

/* The count control is hidden while joined, since the host's count is everyone's, and locked during a mission. */
inline int countHidden(void) { return g_role == HF_SESSION_JOINER; }
inline int countLocked(void) { return countHidden() || g_hostOn || isInGame(); }
inline uint32_t ownSlots(void) { return g_own.slots; }

int setCount(uint32_t slots);
void settingsTick(void);

} // namespace mss
