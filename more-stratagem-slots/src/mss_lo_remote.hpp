#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

constexpr uint32_t kRecordPeer = 0x9E8u;       /* u64: the player a loadout screen record is (screen + slot * 0x9F0 +
                                                * 0x10) */

extern int g_canSend;

inline uint64_t recordPeer(const uint8_t* loadout) { return loadout != nullptr ?get64(loadout + kRecordPeer) : 0; }

void onMessage(HfMod* mod, const HfEventInfo* event, void* user);
void fillExtras(Panel* p, const uint8_t* loadout);
void remoteCards(Panel* p);

} // namespace mss
