/* ---- state ------------------------------------------------------------------------------------------------------- */
#include "mss_state.hpp"
#include "mss_game.hpp"

namespace mss
{

const HfApi* hf;
HfMod* self;
uintptr_t game;
uint32_t g_slots = 8, g_extra = 4; /* the count in force */
int g_foldSet = 1;       /* collapse: loadouts of many rows have the fold strip */
uint32_t g_foldRows = 2; /* collapse_rows: from this many rows */
int g_foldAnimate = 1;   /* collapse_animate: the rows open and close over kFoldSeconds */
int g_foldOn;            /* the strip's code matched */
int g_frameOn;           /* its outline's code matched */

RefreshFn g_refresh;
BuildPanelFn g_buildPanel;
CommitFn g_commit;
WidgetInitFn widgetInit;
WidgetSetTypeFn widgetSetType;
NodeVec2Fn nodeSetPosition, nodeSetPivot, nodeSetAnchor;
NodeAddChildFn nodeAddChild;
NodeVec2Fn nodeSetSize;
NodeInitFn nodeInit;
FrameInitFn frameInit;
SpecialModeFn specialMode;
CommitBroadcastFn commitBroadcast; /* nullptr when its code didn't match */
int g_loadoutCode;   /* the loadout screen's code matched, so the count can go above 4 */
int g_loadoutHooked; /* its hooks are in */
int g_lateHooks;     /* the hooks went in after the first loadout screen may have been built */
HoverFn g_hover;
NavFn g_nav;
SetFocusFn g_setFocus;
SetSlotFn g_setSlot;
OpenPickerFn g_openPicker;
ClosePickerFn g_closePicker;
PickerInputFn g_pickerInput;
StableToTypeFn stableToType;
PlaySoundFn playSound;
InputIndexFn inputIndex;
NavDirFn navDir;
CursorOverFn cursorOver;
ApplyStateFn applyState;
IsHoveredFn isHovered;
AugmentFn g_augment;
LoadAssetsFn g_loadAssets;
ActivateFn g_activate;
ResetFn g_reset;
ListOpenFn g_listOpen;
CopyLoadoutFn g_copyLoadout;
ListUpdateFn g_listUpdate;
NodeFn textInit, nodeLayout, textChanged, frameLayout;
TextFontFn textFont;
TextReleaseFn textRelease;
NodeSetLayerFn nodeSetLayer;
NodeSetAlphaFn nodeSetAlpha;
NodeSetColorFn nodeSetColor;
NodeSetVisibleFn nodeSetVisible;
CooldownFn g_cooldown;
CooldownSystemsFn g_cooldownSystems;
EaglesSpentFn g_eaglesSpent;
EaglesUsedFn g_eaglesUsed;
int g_eaglesOk; /* the Eagles' code matched and is hooked */
AvailableFn g_available;
int g_parkOk;          /* parking's code matched, and the label's hook and the Eagles' are there */
int g_activatingLocal; /* inside the game's activation of a local player's stratagem */
uint32_t g_keyPrev = 'Q', g_keyNext = 'E'; /* virtual-key codes */
int g_wheelOn = 1; /* page_wheel: the mouse wheel changes pages too */
int g_wheelInvert; /* page_wheel_invert: wheel up is the previous page */
int g_pageLock;    /* page_lock: no page change while a stratagem of the page is called in or in hand */
int g_followOk;    /* the in-hand record's code matched, so the pages can follow a stratagem in hand */
BallEndedFn g_ballEnded;
uint32_t g_localPlayer; /* the local player's u32 id as the in-hand record's twin holds it, 0 until seen */
int g_pageAdded = 1;    /* page_added: loadout stratagems other mods add to the list go in the pages too */
int g_pageRearm = 1;    /* page_rearm: Eagle Rearm shows on every page, not only on those that hold an Eagle */
volatile LONG64 g_listSeen; /* GetTickCount64 when the list's update last saw it open */

/* The screen of the pickerInputHook call in progress, and whether it set a slot (a pick, not the back button). */
uint8_t* g_pickingScreen;
int g_picked;

Panel g_panels[kMaxPanels];
uint32_t g_panelCount, g_evictNext;

/* The commit computes uses from the four types at kCommitTypes. A buffer shaped like a panel lets it do that for the
 * extra slots too, into a scratch copy of the record. */
uint8_t g_fakePanel[kCommitTypes + kGameSlots * kWidgetSize];
uint8_t g_scratch[kLoadoutSize];
uint8_t g_saved[kMaxExtra * kLoadoutSlot]; /* the record's extra entries from before the game's wipe */
uint32_t g_logged[kLogKinds];

uint64_t vec2(float x, float y)
{
    uint32_t bx, by;
    memcpy(&bx, &x, 4);
    memcpy(&by, &y, 4);
    return static_cast<uint64_t>(by) << 32 | bx;
}

} // namespace mss
