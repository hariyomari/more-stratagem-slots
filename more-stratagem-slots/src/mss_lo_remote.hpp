#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

/* The game sends a player's loadout to the others with its first 4 stratagems only, so another player's card would
 * show its extra slots empty. Each machine sends its own picks 5 and up through HellForge's mod channel (SDK 16), when
 * they change and every kRemoteResendMs while another player's card is shown, so a late joiner gets them too. Only the
 * display changes, the records stay as the game wrote them. */
constexpr uint32_t kRecordPeer = 0x9E8u;       /* u64: the player a loadout screen record is (screen + slot * 0x9F0 +
                                                * 0x10) */

extern int g_canSend;

inline uint64_t recordPeer(const uint8_t* loadout) { return loadout != nullptr ?get64(loadout + kRecordPeer) : 0; }

void onMessage(HfMod* mod, const HfEventInfo* event, void* user);
void fillExtras(Panel* p, const uint8_t* loadout);
void remoteCards(Panel* p);

} // namespace mss
