#pragma once

#include "mss.hpp"
#include "mss_game.hpp"

namespace panels
{

struct Panel
{
    uint8_t* panel;
    // game::kMaxExtra widgets of game::kWidgetSize, all built. The first `extra` show
    uint8_t* widgets;
    uint32_t extra; // extra slots shown. recount keeps it at the count in force
    uint32_t rows;  // their rows under the game's four
    // the count at its last build. 0 leaves the card the game's until the next build
    uint32_t buildExtra;
    int built;      // initialised and linked under the panel since its last build
    int failed;     // not linked, see buildExtras
    int focus;      // the focused extra slot, or -1
    int hover;      // the extra slot under the mouse, or -1
    int pickRow;    // the row the picker shows, or -1
    uint8_t* strip; // the fold strip's nodes (game::kStripBytes, after the game::kMaxExtra widgets)
    int stripBuilt; // made and linked under the panel since its last build
    int stripOk;    // in use, the card has collapse_rows rows or more
    // how far the strip is in, 0 to 1 before easing. It slides down and fades when out of use
    float stripPos;
    LONGLONG stripTick; // its last step, 0 while it isn't moving
    uint8_t* ctl;       // the count control's nodes (game::kCtlBytes, after the strip)
    int ctlOk;          // made and linked
    int ctlShown;       // shown at the last layout
    int ctlHover;       // the part under the cursor (game::kCtlMinusPart and so on), or -1
    int ctlLooks[3];    // the colours control::draw last gave each part, or -1
    int synced; // syncState ran since its build. Its first run puts the strip in place at once
    // the extra rows are hidden. Set at its build and when its strip comes back into use
    int folded;
    int clickWas;   // another player's card: the left button was down at its last hover
    int stripFocus; // the strip has the focus, so no extra slot has
    int stripHover;
    uint32_t stripColumn; // the column the focus came down from, and goes back up to
    int stripLook;        // what strip::draw last drew (0 plain, 1 hovered, 2 focused), or -1
    float foldPos;        // how far the extra rows are open, 0 to 1 before easing
    LONGLONG foldTick;    // its last step by QueryPerformanceCounter, 0 while it isn't moving
    uint32_t remoteSeen;  // the message count its extra slots were last filled at
};

} // namespace panels

namespace globals
{

extern const HfApi* hfApi;
extern HfMod* hfMod;
extern uintptr_t hfGame;
extern uint32_t slots;
extern uint32_t extra;
extern int foldSet;
extern uint32_t foldRows;
extern int foldAnimate;
extern int foldOn;
extern int frameOn;

} // namespace globals

namespace original
{

extern game::RefreshFn refresh;
extern game::BuildPanelFn buildPanel;
extern game::CommitFn commit;

} // namespace original

namespace game
{

extern WidgetInitFn widgetInit;
extern WidgetSetTypeFn widgetSetType;
extern NodeVec2Fn nodeSetPosition;
extern NodeVec2Fn nodeSetPivot;
extern NodeVec2Fn nodeSetAnchor;
extern NodeAddChildFn nodeAddChild;
extern NodeVec2Fn nodeSetSize;
extern NodeInitFn nodeInit;
extern FrameInitFn frameInit;
extern SpecialModeFn specialMode;
extern CommitBroadcastFn commitBroadcast;

} // namespace game

namespace globals
{

extern int loadoutCode;
extern int loadoutHooked;
extern int lateHooks;

} // namespace globals

namespace original
{

extern game::HoverFn hover;
extern game::NavFn nav;
extern game::SetFocusFn setFocus;
extern game::SetSlotFn setSlot;
extern game::OpenPickerFn openPicker;
extern game::ClosePickerFn closePicker;
extern game::PickerInputFn pickerInput;

} // namespace original

namespace game
{

extern StableToTypeFn stableToType;
extern PlaySoundFn playSound;
extern InputIndexFn inputIndex;
extern NavDirFn navDir;
extern CursorOverFn cursorOver;
extern ApplyStateFn applyState;
extern IsHoveredFn isHovered;

} // namespace game

namespace original
{

extern game::AugmentFn augment;
extern game::LoadAssetsFn loadAssets;
extern game::ActivateFn activate;
extern game::ResetFn reset;
extern game::ListOpenFn listOpen;
extern game::CopyLoadoutFn copyLoadout;
extern game::ListUpdateFn listUpdate;

} // namespace original

namespace game
{

extern NodeFn textInit;
extern NodeFn nodeLayout;
extern NodeFn textChanged;
extern NodeFn frameLayout;
extern TextFontFn textFont;
extern TextReleaseFn textRelease;
extern NodeSetLayerFn nodeSetLayer;
extern NodeSetAlphaFn nodeSetAlpha;
extern NodeSetColorFn nodeSetColor;
extern NodeSetVisibleFn nodeSetVisible;

} // namespace game

namespace original
{

extern game::CooldownFn cooldown;
extern game::CooldownSystemsFn cooldownSystems;
extern game::EaglesSpentFn eaglesSpent;
extern game::EaglesUsedFn eaglesUsed;

} // namespace original

namespace globals
{

extern int eaglesOk;

} // namespace globals

namespace game
{

extern AvailableFn available;

} // namespace game

namespace globals
{

extern int parkOk;
extern int activatingLocal;
extern uint32_t keyPrev;
extern uint32_t keyNext;
extern int wheelOn;
extern int wheelInvert;
extern int pageLock;
extern int followOk;

} // namespace globals

namespace original
{

extern game::BallEndedFn ballEnded;

} // namespace original

namespace globals
{

extern uint32_t localPlayer;
extern int pageAdded;
extern int pageRearm;
extern volatile LONG64 listSeen;
extern uint8_t* pickingScreen;
extern int picked;
extern panels::Panel panelTable[game::kMaxPanels];
extern uint32_t panelCount;
extern uint32_t evictNext;
extern uint8_t fakePanel[game::kCommitTypes + game::kGameSlots * game::kWidgetSize];
extern uint8_t scratch[game::kLoadoutSize];
extern uint8_t savedEntries[game::kMaxExtra * game::kLoadoutSlot];

} // namespace globals

namespace logs
{

// Log lines per kind, so a session's log shows the first few of each without filling up.
enum
{
    kBuild,
    kRefresh,
    kCommit,
    kPick,
    kGuard,
    kPage,
    kLabel,
    kCopy,
    kEagle,
    kRows,
    kWheel,
    kPark,
    kHand,
    kHud,
    kRearm,
    kFold,
    kRemote,
    kSettings,
    kTrim,
    kKinds
};

extern uint32_t counts[kKinds];

inline const uint32_t kLimit[kKinds] = {
    16, 16, 40, 60, 40, 500, 24, 6, 40, 600, 12, 120, 600, 200, 120, 40, 60, 200, 60};

} // namespace logs

namespace game
{

#define LOG_ONCE(kind, ...)                                                                        \
    do                                                                                             \
    {                                                                                              \
        if (logs::counts[kind] < logs::kLimit[kind])                                               \
        {                                                                                          \
            logs::counts[kind]++;                                                                  \
            globals::hfApi->log(globals::hfMod, __VA_ARGS__);                                      \
        }                                                                                          \
    } while (0)

inline uint32_t get32(const uint8_t* at)
{
    uint32_t v;
    memcpy(&v, at, 4);
    return v;
}
inline void put32(uint8_t* at, uint32_t v)
{
    memcpy(at, &v, 4);
}
inline uint64_t get64(const uint8_t* at)
{
    uint64_t v;
    memcpy(&v, at, 8);
    return v;
}
inline void put64(uint8_t* at, uint64_t v)
{
    memcpy(at, &v, 8);
}

uint64_t vec2(float x, float y);

} // namespace game

namespace panels
{

inline uint8_t* extraWidget(const Panel* p, uint32_t k)
{
    return p->widgets + static_cast<size_t>(k) * game::kWidgetSize;
}
inline uint32_t slotCount(const Panel* p)
{
    return game::kGameSlots + p->extra;
}
inline uint8_t* gameSlot(uint8_t* panel, uint32_t i)
{
    return panel + game::kPanelSlots + static_cast<size_t>(i) * game::kWidgetSize;
}

} // namespace panels
