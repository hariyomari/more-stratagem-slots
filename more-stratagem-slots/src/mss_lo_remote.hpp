#pragma once

#include "mss.hpp"
#include "mss_state.hpp"

namespace remote
{

// u64: the player a loadout screen record is (screen + slot * 0x9F0 + 0x10)
constexpr uint32_t kRecordPeer = 0x9E8u;

} // namespace remote

namespace globals
{

extern int canSend;

} // namespace globals

namespace remote
{

inline uint64_t recordPeer(const uint8_t* loadout)
{
    return loadout != nullptr ? game::get64(loadout + kRecordPeer) : 0;
}

void onMessage(HfMod* mod, const HfEventInfo* event, void* user);
void fillExtras(panels::Panel* p, const uint8_t* loadout);
void sync(panels::Panel* p);

} // namespace remote
