/* ---- state ------------------------------------------------------------------------------------------------------- */
#include "mss_state.hpp"
#include "mss_game.hpp"

using game::ActivateFn;
using game::AugmentFn;
using game::BallEndedFn;
using game::BuildPanelFn;
using game::ClosePickerFn;
using game::CommitFn;
using game::CooldownFn;
using game::CooldownSystemsFn;
using game::CopyLoadoutFn;
using game::EaglesSpentFn;
using game::EaglesUsedFn;
using game::HoverFn;
using game::ListOpenFn;
using game::ListUpdateFn;
using game::LoadAssetsFn;
using game::NavFn;
using game::OpenPickerFn;
using game::PickerInputFn;
using game::RefreshFn;
using game::ResetFn;
using game::SetFocusFn;
using game::SetSlotFn;
using panels::Panel;

namespace globals
{

const HfApi* hfApi;
HfMod* hfMod;
uintptr_t hfGame;
uint32_t slots = 8, extra = 4; /* the count in force */
int foldSet = 1;       /* collapse: loadouts of many rows have the fold strip */
uint32_t foldRows = 2; /* collapse_rows: from this many rows */
int foldAnimate = 1;   /* collapse_animate: the rows open and close over game::kFoldSeconds */
int foldOn;            /* the strip's code matched */
int frameOn;           /* its outline's code matched */

} // namespace globals

namespace original
{

RefreshFn refresh;
BuildPanelFn buildPanel;
CommitFn commit;

} // namespace original

namespace game
{

WidgetInitFn widgetInit;
WidgetSetTypeFn widgetSetType;
NodeVec2Fn nodeSetPosition, nodeSetPivot, nodeSetAnchor;
NodeAddChildFn nodeAddChild;
NodeVec2Fn nodeSetSize;
NodeInitFn nodeInit;
FrameInitFn frameInit;
SpecialModeFn specialMode;
CommitBroadcastFn commitBroadcast; /* nullptr when its code didn't match */

} // namespace game

namespace globals
{

int loadoutCode;   /* the loadout screen's code matched, so the count can go above 4 */
int loadoutHooked; /* its hooks are in */
int lateHooks;     /* the hooks went in after the first loadout screen may have been built */

} // namespace globals

namespace original
{

HoverFn hover;
NavFn nav;
SetFocusFn setFocus;
SetSlotFn setSlot;
OpenPickerFn openPicker;
ClosePickerFn closePicker;
PickerInputFn pickerInput;

} // namespace original

namespace game
{

StableToTypeFn stableToType;
PlaySoundFn playSound;
InputIndexFn inputIndex;
NavDirFn navDir;
CursorOverFn cursorOver;
ApplyStateFn applyState;
IsHoveredFn isHovered;

} // namespace game

namespace original
{

AugmentFn augment;
LoadAssetsFn loadAssets;
ActivateFn activate;
ResetFn reset;
ListOpenFn listOpen;
CopyLoadoutFn copyLoadout;
ListUpdateFn listUpdate;

} // namespace original

namespace game
{

NodeFn textInit, nodeLayout, textChanged, frameLayout;
TextFontFn textFont;
TextReleaseFn textRelease;
NodeSetLayerFn nodeSetLayer;
NodeSetAlphaFn nodeSetAlpha;
NodeSetColorFn nodeSetColor;
NodeSetVisibleFn nodeSetVisible;

} // namespace game

namespace original
{

CooldownFn cooldown;
CooldownSystemsFn cooldownSystems;
EaglesSpentFn eaglesSpent;
EaglesUsedFn eaglesUsed;

} // namespace original

namespace globals
{

int eaglesOk; /* the Eagles' code matched and is hooked */

} // namespace globals

namespace game
{

AvailableFn available;

} // namespace game

namespace globals
{

int parkOk;          /* parking's code matched, and the label's hook and the Eagles' are there */
int activatingLocal; /* inside the game's activation of a local player's stratagem */
uint32_t keyPrev = 'Q', keyNext = 'E'; /* virtual-key codes */
int wheelOn = 1; /* page_wheel: the mouse wheel changes pages too */
int wheelInvert; /* page_wheel_invert: wheel up is the previous page */
int pageLock;    /* page_lock: no page change while a stratagem of the page is called in or in hand */
int followOk;    /* the in-hand record's code matched, so the pages can follow a stratagem in hand */

} // namespace globals

namespace original
{

BallEndedFn ballEnded;

} // namespace original

namespace globals
{

uint32_t localPlayer; /* the local player's u32 id as the in-hand record's twin holds it, 0 until seen */
int pageAdded = 1;    /* page_added: loadout stratagems other mods add to the list go in the pages too */
int pageRearm = 1;    /* page_rearm: Eagle Rearm shows on every page, not only on those that hold an Eagle */
volatile LONG64 listSeen; /* GetTickCount64 when the list's update last saw it open */

/* The screen of the loadout::pickerInputHook call in progress, and whether it set a slot (a pick, not the back button). */
uint8_t* pickingScreen;
int picked;

Panel panelTable[game::kMaxPanels];
uint32_t panelCount, evictNext;

/* The commit computes uses from the four types at game::kCommitTypes. A buffer shaped like a panel lets it do that for the
 * extra slots too, into a scratch copy of the record. */
uint8_t fakePanel[game::kCommitTypes + game::kGameSlots * game::kWidgetSize];
uint8_t scratch[game::kLoadoutSize];
uint8_t savedEntries[game::kMaxExtra * game::kLoadoutSlot]; /* the record's extra entries from before the game's wipe */

} // namespace globals

namespace logs
{

uint32_t counts[kKinds];

} // namespace logs

namespace game
{

uint64_t vec2(float x, float y)
{
    uint32_t bx, by;
    memcpy(&bx, &x, 4);
    memcpy(&by, &y, 4);
    return static_cast<uint64_t>(by) << 32 | bx;
}

} // namespace game
