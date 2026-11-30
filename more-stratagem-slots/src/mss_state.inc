/* ---- state ------------------------------------------------------------------------------------------------------- */

typedef struct
{
    uint8_t* panel;
    uint8_t* widgets; /* MAX_EXTRA widgets of WIDGET_SIZE, all built; the first `extra` show */
    uint32_t extra;   /* the extra slots it shows: the count in force (Recount follows it while the card is up) */
    uint32_t rows;    /* ... and their rows under the game's four */
    uint32_t build_extra; /* the count when BuildPanel last built it (0: the card stays the game's until its next build) */
    int built;        /* initialised and linked under the panel since its last build */
    int failed;       /* not linked: see BuildExtras */
    int focus;        /* the focused extra slot, or -1 */
    int hover;        /* the extra slot under the mouse, or -1 */
    int pick_row;     /* PlaceSlots: the row the picker shows, or -1 */
    uint8_t* strip;   /* the fold strip's nodes (STRIP_BYTES, after the MAX_EXTRA widgets) */
    int strip_built;  /* ... made and linked under the panel since its last build */
    int strip_ok;     /* ... and in use: the card has collapse_rows rows or more (StripWanted) */
    float strip_pos;  /* how far the strip is in, 0 to 1 (before easing): it slides down and fades when out of use */
    LONGLONG strip_tick; /* ... and its last step; 0 while it is not moving */
    uint8_t* ctl;     /* the count control's nodes (CTL_BYTES, after the strip) */
    int ctl_ok;       /* ... made and linked */
    int ctl_shown;    /* ... shown at the last layout (CtlShown then) */
    int ctl_hover;    /* the cursor is over its - (CTL_MINUS_PART), count or + part, or -1 */
    int ctl_looks[3]; /* CtlDraw: each part's colours now, or -1 */
    int synced;       /* SyncState ran since its build (the first one puts the strip in place at once) */
    int folded;       /* its rows under the game's four are hidden (its strip folds them): from its build, and when its
                       * strip comes back into use */
    int click_was;    /* another player's card: the left button was down at its last hover (its strip's click) */
    int strip_focus;  /* the strip has the focus (and no extra slot has) */
    int strip_hover;  /* the cursor is over the strip */
    uint32_t strip_column; /* the column the focus came down to the strip from, and goes back up to */
    int strip_look;   /* StripDraw: the colours it has (0 plain, 1 hovered, 2 focused), or -1 */
    float fold_pos;   /* how far the rows under the game's four are open, 0 to 1 (before easing): it follows the fold */
    LONGLONG fold_tick; /* ... and its last step, by QueryPerformanceCounter; 0 while it is not moving */
    uint32_t remote_seen; /* RemoteCards: the last message count its extra slots were filled at */
} Panel;

static const HfApi* hf;
static HfMod* self;
static uintptr_t game;
static uint32_t g_slots = 8, g_extra = 4; /* the count in force: the next loadout card built takes it */
static int g_fold_set = 1;        /* collapse: loadouts of many rows have the fold strip */
static uint32_t g_fold_rows = 2;  /* collapse_rows: ... those of this many rows or more */
static int g_fold_animate = 1;    /* collapse_animate: the rows open and close over FOLD_SECONDS, not at once */
static int g_fold_on;             /* the strip's code matched (a card gets a strip by the settings at its build) */
static int g_frame_on;            /* ... and its outline's */

static RefreshFn g_refresh;
static BuildPanelFn g_build_panel;
static CommitFn g_commit;
static WidgetInitFn widget_init;
static WidgetSetTypeFn widget_set_type;
static NodeVec2Fn node_set_position, node_set_pivot, node_set_anchor;
static NodeAddChildFn node_add_child;
static NodeVec2Fn node_set_size;
static NodeInitFn node_init;
static FrameInitFn frame_init;
static SpecialModeFn special_mode;
static CommitBroadcastFn commit_broadcast; /* NULL: its code did not match */
static int g_loadout_code;        /* the loadout screen's code matched: the count can go above 4 */
static int g_loadout_hooked;      /* ... and its hooks are in */
static int g_late_hooks;          /* they went in after the first loadout screen may have been built */
static HoverFn g_hover;
static NavFn g_nav;
static SetFocusFn g_set_focus;
static SetSlotFn g_set_slot;
static OpenPickerFn g_open_picker;
static ClosePickerFn g_close_picker;
static PickerInputFn g_picker_input;
static StableToTypeFn stable_to_type;
static PlaySoundFn play_sound;
static InputIndexFn input_index;
static NavDirFn nav_dir;
static CursorOverFn cursor_over;
static ApplyStateFn apply_state;
static IsHoveredFn is_hovered;
static AugmentFn g_augment;
static LoadAssetsFn g_load_assets;
static ActivateFn g_activate;
static ResetFn g_reset;
static ListOpenFn g_list_open;
static CopyLoadoutFn g_copy_loadout;
static ListUpdateFn g_list_update;
static NodeFn text_init, node_layout, text_changed, frame_layout;
static TextFontFn text_font;
static TextReleaseFn text_release;
static NodeSetLayerFn node_set_layer;
static NodeSetAlphaFn node_set_alpha;
static NodeSetColorFn node_set_color;
static NodeSetVisibleFn node_set_visible;
static CooldownFn g_cooldown;
static CooldownSystemsFn g_cooldown_systems;
static EaglesSpentFn g_eagles_spent;
static EaglesUsedFn g_eagles_used;
static int g_eagles_ok;           /* the Eagles' code matched and is hooked */
static AvailableFn g_available;
static int g_park_ok;             /* parking's code matched (and the label's hook and the Eagles' are there) */
static int g_activating_local;    /* inside the game's activation of a local player's stratagem */
static uint32_t g_key_prev = 'Q', g_key_next = 'E'; /* virtual-key codes */
static int g_wheel_on = 1;        /* page_wheel: the mouse wheel changes pages too */
static int g_wheel_invert;        /* page_wheel_invert: wheel up is the previous page, not the next */
static int g_page_lock;           /* page_lock: no page change while a stratagem of the page is called in or in hand */
static int g_follow_ok;           /* the in-hand record's code matched (and the Eagles' is there): the pages can follow
                                   * a stratagem in hand */
static BallEndedFn g_ball_ended;
static uint32_t g_local_player;   /* the local player's u32 id, as the in-hand record's twin holds it (0: not seen yet) */
static int g_page_added = 1;      /* page_added: loadout stratagems other mods add to the list go in the pages too */
static int g_page_rearm = 1;      /* page_rearm: Eagle Rearm shows on every page, not only on those that hold an Eagle */
static volatile LONG64 g_list_seen; /* GetTickCount64 when the list's update last saw it open */

/* PickerInput's call in progress (its screen), and whether it set a slot (a pick, not the back button) */
static uint8_t* g_picking_screen;
static int g_picked;

static Panel g_panels[MAX_PANELS];
static uint32_t g_panel_count, g_evict_next;

/* The commit computes uses from the four types at COMMIT_TYPES; a buffer shaped like a panel lets it do that for the
 * extra slots too, into a scratch copy of the record. */
static uint8_t g_fake_panel[COMMIT_TYPES + GAME_SLOTS * WIDGET_SIZE];
static uint8_t g_scratch[LOADOUT_SIZE];
static uint8_t g_saved[MAX_EXTRA * LOADOUT_SLOT]; /* Commit: the record's extra entries from before the game's wipe */

/* Log lines per kind, so a session's log shows the first few of each without filling up. */
enum { LOG_BUILD, LOG_REFRESH, LOG_COMMIT, LOG_PICK, LOG_GUARD, LOG_PAGE, LOG_LABEL, LOG_COPY, LOG_EAGLE, LOG_ROWS,
       LOG_WHEEL, LOG_PARK, LOG_HAND, LOG_HUD, LOG_REARM, LOG_FOLD, LOG_REMOTE, LOG_SETTINGS, LOG_TRIM, LOG_KINDS };
static uint32_t g_logged[LOG_KINDS];
static const uint32_t kLogLimit[LOG_KINDS] = { 16, 16, 40, 60, 40, 500, 24, 6, 40, 600, 12, 120, 600, 200, 120, 40, 60,
                                               200, 60 };
#define LOG_ONCE(kind, ...) do { if (g_logged[kind] < kLogLimit[kind]) { g_logged[kind]++; hf->log(self, __VA_ARGS__); } } while (0)

static uint32_t Get32(const uint8_t* at) { uint32_t v; memcpy(&v, at, 4); return v; }
static void Put32(uint8_t* at, uint32_t v) { memcpy(at, &v, 4); }
static uint64_t Get64(const uint8_t* at) { uint64_t v; memcpy(&v, at, 8); return v; }
static void Put64(uint8_t* at, uint64_t v) { memcpy(at, &v, 8); }

static uint64_t Vec2(float x, float y)
{
    uint32_t bx, by;
    memcpy(&bx, &x, 4);
    memcpy(&by, &y, 4);
    return (uint64_t)by << 32 | bx;
}

static uint8_t* Extra(const Panel* p, uint32_t k) { return p->widgets + (size_t)k * WIDGET_SIZE; }
static uint32_t PanelSlots(const Panel* p) { return GAME_SLOTS + p->extra; }
static uint8_t* GameSlot(uint8_t* panel, uint32_t i) { return panel + PANEL_SLOTS + (size_t)i * WIDGET_SIZE; }

