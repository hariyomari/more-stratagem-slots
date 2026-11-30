#pragma once
#include "mss.hpp"
#include "mss_state.hpp"

namespace mss
{

constexpr uint32_t kArmedType = 8u;
constexpr uint32_t kTwinRow = 4u;
constexpr uint32_t kHeldGraceMs = 6000u; /* a held entry stays this long after it left the hand: the throw's flight */
constexpr uint32_t kHandSettleMs = 200u; /* an in-hand record naming a row that holds another entry is believed after
                                          * this */

typedef struct { uint8_t* record; uint8_t* twin; uint32_t type, row; } Hand;

inline int following(void) { return !g_pageLock && g_followOk; }

int handOf(Hand* hand);

/* The last write to the in-hand record, looked at again an update later (does the game keep it?). */
struct HandMoved { int pending; uint32_t type, row; int twin; };

extern HandMoved g_handMoved;

int handMove(uint32_t type, uint32_t from, uint32_t to, uint32_t count, const char* why);

extern volatile LONG g_flashRows;
extern volatile LONG64 g_flashUntil;

int switchPage(uint32_t to, const char* why, int force);
void augmentHook(uint8_t* record);
uint64_t resetHook(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group);
uint8_t* copyLoadoutHook(uint64_t unused, uint8_t* out, uint64_t peer);
void loadAssetsHook(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra);
int bring(uint32_t k, const char* why);
uint64_t activateHook(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag);
void ballEndedHook(uint64_t unused, uint32_t player, uint32_t* ball);
void listOpenHook(uint8_t* hud, uint8_t open);

} // namespace mss
