#pragma once

#include "mss.hpp"
#include "mss_state.hpp"

namespace hand
{

constexpr uint32_t kArmedType = 8u;
constexpr uint32_t kTwinRow = 4u;
// a held entry stays this long after it left the hand: the throw's flight
constexpr uint32_t kHeldGraceMs = 6000u;
// an in-hand record naming a row that holds another entry is believed after this
constexpr uint32_t kHandSettleMs = 200u;

struct Hand
{
    uint8_t* record;
    uint8_t* twin;
    uint32_t type;
    uint32_t row;
};

inline int following()
{
    return !globals::pageLock && globals::followOk;
}

int read(Hand* hand);

struct Moved
{
    int pending;
    uint32_t type;
    uint32_t row;
    int twin;
};

} // namespace hand

namespace globals
{

extern hand::Moved handMoved;

} // namespace globals

namespace hand
{

int move(uint32_t type, uint32_t from, uint32_t to, uint32_t count, const char* why);

} // namespace hand

namespace globals
{

extern volatile LONG flashRows;
extern volatile LONG64 flashUntil;

} // namespace globals

namespace pages
{

int switchTo(uint32_t to, const char* why, int force);
void augmentHook(uint8_t* record);
uint64_t resetHook(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group);
uint8_t* copyLoadoutHook(uint64_t unused, uint8_t* out, uint64_t peer);
void loadAssetsHook(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra);

} // namespace pages

namespace hand
{

int bring(uint32_t k, const char* why);
uint64_t activateHook(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag);
void ballEndedHook(uint64_t unused, uint32_t player, uint32_t* ball);

} // namespace hand

namespace pages
{

void listOpenHook(uint8_t* hud, uint8_t open);

} // namespace pages
