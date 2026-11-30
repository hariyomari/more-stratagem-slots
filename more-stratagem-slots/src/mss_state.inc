/* ---- state ------------------------------------------------------------------------------------------------------- */

typedef struct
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
} Panel;

static const HfApi* hf;
static HfMod* self;
static uintptr_t game;
static uint32_t g_slots = 8, g_extra = 4; /* the count in force */
static int g_foldSet = 1;       /* collapse: loadouts of many rows have the fold strip */
static uint32_t g_foldRows = 2; /* collapse_rows: from this many rows */
static int g_foldAnimate = 1;   /* collapse_animate: the rows open and close over kFoldSeconds */
static int g_foldOn;            /* the strip's code matched */
static int g_frameOn;           /* its outline's code matched */

static RefreshFn g_refresh;
static BuildPanelFn g_buildPanel;
static CommitFn g_commit;
static WidgetInitFn widgetInit;
static WidgetSetTypeFn widgetSetType;
static NodeVec2Fn nodeSetPosition, nodeSetPivot, nodeSetAnchor;
static NodeAddChildFn nodeAddChild;
static NodeVec2Fn nodeSetSize;
static NodeInitFn nodeInit;
static FrameInitFn frameInit;
static SpecialModeFn specialMode;
static CommitBroadcastFn commitBroadcast; /* NULL when its code didn't match */
static int g_loadoutCode;   /* the loadout screen's code matched, so the count can go above 4 */
static int g_loadoutHooked; /* its hooks are in */
static int g_lateHooks;     /* the hooks went in after the first loadout screen may have been built */
static HoverFn g_hover;
static NavFn g_nav;
static SetFocusFn g_setFocus;
static SetSlotFn g_setSlot;
static OpenPickerFn g_openPicker;
static ClosePickerFn g_closePicker;
static PickerInputFn g_pickerInput;
static StableToTypeFn stableToType;
static PlaySoundFn playSound;
static InputIndexFn inputIndex;
static NavDirFn navDir;
static CursorOverFn cursorOver;
static ApplyStateFn applyState;
static IsHoveredFn isHovered;
static AugmentFn g_augment;
static LoadAssetsFn g_loadAssets;
static ActivateFn g_activate;
static ResetFn g_reset;
static ListOpenFn g_listOpen;
static CopyLoadoutFn g_copyLoadout;
static ListUpdateFn g_listUpdate;
static NodeFn textInit, nodeLayout, textChanged, frameLayout;
static TextFontFn textFont;
static TextReleaseFn textRelease;
static NodeSetLayerFn nodeSetLayer;
static NodeSetAlphaFn nodeSetAlpha;
static NodeSetColorFn nodeSetColor;
static NodeSetVisibleFn nodeSetVisible;
static CooldownFn g_cooldown;
static CooldownSystemsFn g_cooldownSystems;
static EaglesSpentFn g_eaglesSpent;
static EaglesUsedFn g_eaglesUsed;
static int g_eaglesOk; /* the Eagles' code matched and is hooked */
static AvailableFn g_available;
static int g_parkOk;          /* parking's code matched, and the label's hook and the Eagles' are there */
static int g_activatingLocal; /* inside the game's activation of a local player's stratagem */
static uint32_t g_keyPrev = 'Q', g_keyNext = 'E'; /* virtual-key codes */
static int g_wheelOn = 1; /* page_wheel: the mouse wheel changes pages too */
static int g_wheelInvert; /* page_wheel_invert: wheel up is the previous page */
static int g_pageLock;    /* page_lock: no page change while a stratagem of the page is called in or in hand */
static int g_followOk;    /* the in-hand record's code matched, so the pages can follow a stratagem in hand */
static BallEndedFn g_ballEnded;
static uint32_t g_localPlayer; /* the local player's u32 id as the in-hand record's twin holds it, 0 until seen */
static int g_pageAdded = 1;    /* page_added: loadout stratagems other mods add to the list go in the pages too */
static int g_pageRearm = 1;    /* page_rearm: Eagle Rearm shows on every page, not only on those that hold an Eagle */
static volatile LONG64 g_listSeen; /* GetTickCount64 when the list's update last saw it open */

/* The screen of the pickerInputHook call in progress, and whether it set a slot (a pick, not the back button). */
static uint8_t* g_pickingScreen;
static int g_picked;

static Panel g_panels[kMaxPanels];
static uint32_t g_panelCount, g_evictNext;

/* The commit computes uses from the four types at kCommitTypes. A buffer shaped like a panel lets it do that for the
 * extra slots too, into a scratch copy of the record. */
static uint8_t g_fakePanel[kCommitTypes + kGameSlots * kWidgetSize];
static uint8_t g_scratch[kLoadoutSize];
static uint8_t g_saved[kMaxExtra * kLoadoutSlot]; /* the record's extra entries from before the game's wipe */

/* Log lines per kind, so a session's log shows the first few of each without filling up. */
enum { kLogBuild, kLogRefresh, kLogCommit, kLogPick, kLogGuard, kLogPage, kLogLabel, kLogCopy, kLogEagle, kLogRows,
       kLogWheel, kLogPark, kLogHand, kLogHud, kLogRearm, kLogFold, kLogRemote, kLogSettings, kLogTrim, kLogKinds };
static uint32_t g_logged[kLogKinds];
static const uint32_t kLogLimit[kLogKinds] = { 16, 16, 40, 60, 40, 500, 24, 6, 40, 600, 12, 120, 600, 200, 120, 40, 60,
                                               200, 60 };
#define LOG_ONCE(kind, ...) do { if (g_logged[kind] < kLogLimit[kind]) { g_logged[kind]++; hf->log(self, __VA_ARGS__); } } while (0)

static uint32_t get32(const uint8_t* at) { uint32_t v; memcpy(&v, at, 4); return v; }
static void put32(uint8_t* at, uint32_t v) { memcpy(at, &v, 4); }
static uint64_t get64(const uint8_t* at) { uint64_t v; memcpy(&v, at, 8); return v; }
static void put64(uint8_t* at, uint64_t v) { memcpy(at, &v, 8); }

static uint64_t vec2(float x, float y)
{
    uint32_t bx, by;
    memcpy(&bx, &x, 4);
    memcpy(&by, &y, 4);
    return (uint64_t)by << 32 | bx;
}

static uint8_t* extraWidget(const Panel* p, uint32_t k) { return p->widgets + (size_t)k * kWidgetSize; }
static uint32_t panelSlots(const Panel* p) { return kGameSlots + p->extra; }
static uint8_t* gameSlot(uint8_t* panel, uint32_t i) { return panel + kPanelSlots + (size_t)i * kWidgetSize; }

