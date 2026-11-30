#pragma once
#include "mss.hpp"
#include "mss_game.hpp"

namespace mss
{

struct Panel
{
    uint8_t* panel;
    uint8_t* widgets; /* kMaxExtra widgets of kWidgetSize, all built. The first `extra` show */
    uint32_t extra;   /* extra slots shown. recount keeps it at the count in force */
    uint32_t rows;    /* their rows under the game's four */
    uint32_t buildExtra; /* the count at its last build. 0 leaves the card the game's until the next build */
    int built;      /* initialised and linked under the panel since its last build */
    int failed;     /* not linked, see buildExtras */
    int focus;      /* the focused extra slot, or -1 */
    int hover;      /* the extra slot under the mouse, or -1 */
    int pickRow;    /* the row the picker shows, or -1 */
    uint8_t* strip; /* the fold strip's nodes (kStripBytes, after the kMaxExtra widgets) */
    int stripBuilt; /* made and linked under the panel since its last build */
    int stripOk;    /* in use, the card has collapse_rows rows or more */
    float stripPos; /* how far the strip is in, 0 to 1 before easing. It slides down and fades when out of use */
    LONGLONG stripTick; /* its last step, 0 while it isn't moving */
    uint8_t* ctl;    /* the count control's nodes (kCtlBytes, after the strip) */
    int ctlOk;       /* made and linked */
    int ctlShown;    /* shown at the last layout */
    int ctlHover;    /* the part under the cursor (kCtlMinusPart and so on), or -1 */
    int ctlLooks[3]; /* the colours ctlDraw last gave each part, or -1 */
    int synced;      /* syncState ran since its build. Its first run puts the strip in place at once */
    int folded;      /* the extra rows are hidden. Set at its build and when its strip comes back into use */
    int clickWas;    /* another player's card: the left button was down at its last hover */
    int stripFocus;  /* the strip has the focus, so no extra slot has */
    int stripHover;
    uint32_t stripColumn; /* the column the focus came down from, and goes back up to */
    int stripLook; /* what stripDraw last drew (0 plain, 1 hovered, 2 focused), or -1 */
    float foldPos; /* how far the extra rows are open, 0 to 1 before easing */
    LONGLONG foldTick; /* its last step by QueryPerformanceCounter, 0 while it isn't moving */
    uint32_t remoteSeen; /* the message count its extra slots were last filled at */
};

inline const HfApi* hf;

extern HfMod* self;
extern uintptr_t game;
extern uint32_t g_slots, g_extra;
extern int g_foldSet;
extern uint32_t g_foldRows;
extern int g_foldAnimate;
extern int g_foldOn;
extern int g_frameOn;
extern RefreshFn g_refresh;
extern BuildPanelFn g_buildPanel;
extern CommitFn g_commit;
extern WidgetInitFn widgetInit;
extern WidgetSetTypeFn widgetSetType;
extern NodeVec2Fn nodeSetPosition, nodeSetPivot, nodeSetAnchor;
extern NodeAddChildFn nodeAddChild;
extern NodeVec2Fn nodeSetSize;
extern NodeInitFn nodeInit;
extern FrameInitFn frameInit;
extern SpecialModeFn specialMode;
extern CommitBroadcastFn commitBroadcast;
extern int g_loadoutCode;
extern int g_loadoutHooked;
extern int g_lateHooks;
extern HoverFn g_hover;
extern NavFn g_nav;
extern SetFocusFn g_setFocus;
extern SetSlotFn g_setSlot;
extern OpenPickerFn g_openPicker;
extern ClosePickerFn g_closePicker;
extern PickerInputFn g_pickerInput;
extern StableToTypeFn stableToType;
extern PlaySoundFn playSound;
extern InputIndexFn inputIndex;
extern NavDirFn navDir;
extern CursorOverFn cursorOver;
extern ApplyStateFn applyState;
extern IsHoveredFn isHovered;
extern AugmentFn g_augment;
extern LoadAssetsFn g_loadAssets;
extern ActivateFn g_activate;
extern ResetFn g_reset;
extern ListOpenFn g_listOpen;
extern CopyLoadoutFn g_copyLoadout;
extern ListUpdateFn g_listUpdate;
extern NodeFn textInit, nodeLayout, textChanged, frameLayout;
extern TextFontFn textFont;
extern TextReleaseFn textRelease;
extern NodeSetLayerFn nodeSetLayer;
extern NodeSetAlphaFn nodeSetAlpha;
extern NodeSetColorFn nodeSetColor;
extern NodeSetVisibleFn nodeSetVisible;
extern CooldownFn g_cooldown;
extern CooldownSystemsFn g_cooldownSystems;
extern EaglesSpentFn g_eaglesSpent;
extern EaglesUsedFn g_eaglesUsed;
extern int g_eaglesOk;
extern AvailableFn g_available;
extern int g_parkOk;
extern int g_activatingLocal;
extern uint32_t g_keyPrev, g_keyNext;
extern int g_wheelOn;
extern int g_wheelInvert;
extern int g_pageLock;
extern int g_followOk;
extern BallEndedFn g_ballEnded;
extern uint32_t g_localPlayer;
extern int g_pageAdded;
extern int g_pageRearm;
extern volatile LONG64 g_listSeen;
extern uint8_t* g_pickingScreen;
extern int g_picked;
extern Panel g_panels[kMaxPanels];
extern uint32_t g_panelCount, g_evictNext;
extern uint8_t g_fakePanel[kCommitTypes + kGameSlots * kWidgetSize];
extern uint8_t g_scratch[kLoadoutSize];
extern uint8_t g_saved[kMaxExtra * kLoadoutSlot];

/* Log lines per kind, so a session's log shows the first few of each without filling up. */
enum { kLogBuild, kLogRefresh, kLogCommit, kLogPick, kLogGuard, kLogPage, kLogLabel, kLogCopy, kLogEagle, kLogRows,
       kLogWheel, kLogPark, kLogHand, kLogHud, kLogRearm, kLogFold, kLogRemote, kLogSettings, kLogTrim, kLogKinds };

extern uint32_t g_logged[kLogKinds];

inline const uint32_t kLogLimit[kLogKinds] = { 16, 16, 40, 60, 40, 500, 24, 6, 40, 600, 12, 120, 600, 200, 120, 40, 60,
                                               200, 60 };
#define LOG_ONCE(kind, ...) do { if (g_logged[kind] < kLogLimit[kind]) { g_logged[kind]++; hf->log(self, __VA_ARGS__); } } while (0)

inline uint32_t get32(const uint8_t* at) { uint32_t v; memcpy(&v, at, 4); return v; }
inline void put32(uint8_t* at, uint32_t v) { memcpy(at, &v, 4); }
inline uint64_t get64(const uint8_t* at) { uint64_t v; memcpy(&v, at, 8); return v; }
inline void put64(uint8_t* at, uint64_t v) { memcpy(at, &v, 8); }

uint64_t vec2(float x, float y);

inline uint8_t* extraWidget(const Panel* p, uint32_t k) { return p->widgets + static_cast<size_t>(k) * kWidgetSize; }
inline uint32_t panelSlots(const Panel* p) { return kGameSlots + p->extra; }
inline uint8_t* gameSlot(uint8_t* panel, uint32_t i)
{
    return panel + kPanelSlots + static_cast<size_t>(i) * kWidgetSize;
}

} // namespace mss
