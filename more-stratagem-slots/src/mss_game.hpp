#pragma once
#include "mss.hpp"

namespace mss
{

constexpr uint32_t kRvaRefresh = 0x1895A20u;
constexpr uint32_t kRvaBuildPanel = 0x1893F30u;
constexpr uint32_t kRvaCommit = 0x18966A0u;
constexpr uint32_t kRvaWidgetInit = 0x1892DB0u;
constexpr uint32_t kRvaWidgetSetType = 0x1893600u;
constexpr uint32_t kRvaNodeSetPosition = 0x14476A0u;
constexpr uint32_t kRvaNodeSetPivot = 0x144F160u;
constexpr uint32_t kRvaNodeSetAnchor = 0x144F0D0u;
constexpr uint32_t kRvaNodeAddChild = 0x144C5C0u;
constexpr uint32_t kRvaNodeSetSize = 0x1447160u;
constexpr uint32_t kRvaNodeInit = 0x1446840u;    /* UiNode_Init(node, kind): 1 a box of 272 bytes, 5 a filled rectangle
                                                  * of 280 */
constexpr uint32_t kRvaFrameInit = 0x17909F0u;   /* (frame, layer): the outline of a slot widget, a box of six images
                                                  * (2456 bytes) */
constexpr uint32_t kRvaFrameLayout = 0x1791380u; /* (frame): sizes its images for the frame's size, thickness and side
                                                  * gap */
constexpr uint32_t kRvaSpecialMode = 0x11DF110u; /* the refresh skips types 77 and 90 while this is true */
constexpr uint32_t kRvaStratagemInfo = 0x37CB600u; /* StratagemInfo* [type] */
constexpr uint32_t kRvaGStratagemRows = 0x348E3FCu; /* u32: the info rows the game loaded (149). With mods' stratagems
                                                     * HellForge writes the number of types there (the game's 150 and
                                                     * the mods') */
constexpr uint32_t kRvaCooldownTable = 0x135C312u; /* lea r13, [the stratagem info table]: HellForge moves the table for
                                                    * stratagem mods and patches this lea, so the table is read from
                                                    * it */
/* focus and picking */
constexpr uint32_t kRvaHover = 0x1894BC0u;    /* (P, _, cursor off): per frame, which widget the cursor is over -> P +
                                               * 55656 */
constexpr uint32_t kRvaNav = 0x18950B0u;      /* (P, input, _, nav on): directions and the click; 2/1 open the picker */
constexpr uint32_t kRvaSetFocus = 0x1895770u; /* (P, index) */
constexpr uint32_t kRvaSetSlot = 0x189D050u;  /* (card, slot, stable id): ignores slot >= 4 */
constexpr uint32_t kRvaCommitBroadcast = 0x189D120u; /* LobbyCard_CommitAndBroadcast(card, -1): commits the card's slots
                                                      * into its record (card + 126448) and sends the loadout to the
                                                      * other players, as after a pick */
constexpr uint32_t kRvaOpenPicker = 0x146E9D0u;  /* (screen): mode screen + 10264, target slot screen + 10268 = the
                                                  * focus */
constexpr uint32_t kRvaClosePicker = 0x146F3B0u; /* (screen, _) */
constexpr uint32_t kRvaPickerInput = 0x146E0A0u; /* (screen, input): a pick in stratagem mode sets the slot, commits,
                                                  * advances */
constexpr uint32_t kRvaScreenCards = 0x1466AE2u; /* lea rsi, [rdi + 0x53A78]: the screen's cards (0x1EE18 each, the
                                                  * local one first) */
constexpr uint32_t kRvaStableToType = 0x11F2490u;
constexpr uint32_t kRvaPlaySound = 0x1327F50u;  /* (_, sound id) */
constexpr uint32_t kRvaInputIndex = 0x585B80u;  /* (action) -> index into the input state's 32-byte entries at +808 */
constexpr uint32_t kRvaNavDir = 0x178E020u;     /* (input) -> 1 to the equipment row, 2 back, 3 left, 4 right */
constexpr uint32_t kRvaCursorOver = 0x178F970u; /* (cursor, node, 0) */
constexpr uint32_t kRvaApplyState = 0x18932F0u; /* (widget): redraws from its state bits */
constexpr uint32_t kRvaIsHovered = 0x1893550u;  /* (widget): updates the hover bit from the cursor, returns it */
constexpr uint32_t kRvaGInputMode = 0x347CF18u; /* pointer; +924372 the mouse is in use, +924373 the virtual cursor */
constexpr uint32_t kRvaGCursor = 0x347CE38u;    /* pointer; +1520 the cursor */
/* The game's limit of 16 */
constexpr uint32_t kRvaAugment = 0xB4EEC0u; /* (record): the game's systems append their entries after the picks (linked
                                               types like Eagle Rearm, mission stratagems...), unchecked */
constexpr uint32_t kRvaBroadcastCommit = 0x189D24Du; /* LobbyCard_CommitAndBroadcast: lea rcx, [rbx + 0x5B78]; call
                                                      * commit (a local copy it then packs into lists of 16, unchecked);
                                                      * returns to kRvaBroadcastReturn */
constexpr uint32_t kRvaBroadcastReturn = 0x189D259u;
constexpr uint32_t kRvaLoadAssets = 0x1364C00u; /* PlayerHistory_LoadLoadout(entry, stage, ack, peer, _): requests the
                                                 * packages of the entry's list by type, keeps a copy at +0xA28 that the
                                                 * release walks */
constexpr uint32_t kRvaActivate = 0x66E6D0u;    /* StratagemInput_ActivateMatch(_, peer, {type, slot}, where, _): uses
                                                 * that slot */
constexpr uint32_t kRvaReset = 0x66EFD0u;       /* PlayerHistory_ResetStratagems(_, peer u32, preset, _): the list's
                                                 * count to 0 */
constexpr uint32_t kRvaListOpen = 0x1835630u;   /* HudStratagemList_SetOpen(hud, open): the in-mission list (held
                                                 * stratagem key) */
constexpr uint32_t kRvaGHistory = 0x347CE50u;   /* pointer: PlayerHistory, entries of 5776 bytes, their count at
                                                 * +184832 */
constexpr uint32_t kRvaLocalPeerRead = 0x189D231u; /* mov rax, [game + kRvaGNetwork]; ...; mov rcx, [rax + 0xB398] */
constexpr uint32_t kRvaGNetwork = 0x347CEF0u; /* pointer; +0xB398 u64 the local player's id (PlayerHistory entries'
                                               * +0) */
constexpr uint32_t kNetworkLocalPeer = 0xB398u;
constexpr uint32_t kRvaCopyLoadout = 0x1361F40u; /* PlayerHistory_CopyLoadout(_, out, peer) -> out: out[0] = found, out
                                                  * + 8 the player's list as a record (the lobby takes the loadouts back
                                                  * after a mission) */
constexpr uint32_t kRvaHistory = 0x13620A0u;     /* (_, peer, record, _): copies the record's entries into stack lists
                                                  * of 16, unchecked; more crash in 0x11E82D0 (ready-up, mission
                                                  * start) */
/* The page label: a text node of the game's own kind under the in-mission list's first row, set up the way the row
 * sets up its name (HudStratagemRow_Init 0x18358D0, at row + 8232) and given text the way the row update does */
constexpr uint32_t kRvaListUpdate = 0x1834A10u;   /* HudStratagemList_Update(list, float, u32, float): every frame */
constexpr uint32_t kRvaTextInit = 0x143D390u;     /* (node): a text node (kind 9) */
constexpr uint32_t kRvaTextFont = 0x11F7340u;     /* (node, style, 1, 1, scale, 0): the list's names are style 3 at
                                                   * 1.0 */
constexpr uint32_t kRvaNodeLayout = 0x144E1A0u;   /* (node): a text node measures its text (its size, for the pivot) */
constexpr uint32_t kRvaTextChanged = 0x143DE70u;  /* (node): its text changed */
constexpr uint32_t kRvaTextRelease = 0x12ED700u;  /* (_, cache): frees a text node's cache (node + 272), on a change of
                                                   * text */
constexpr uint32_t kRvaNodeSetLayer = 0x14491F0u; /* (node, u16): the names are 553 */
constexpr uint32_t kRvaNodeSetAlpha = 0x1448AD0u; /* (node, float) */
constexpr uint32_t kRvaNodeSetColor = 0x1448690u; /* (node, float rgb[3]) */
constexpr uint32_t kRvaNodeSetVisible = 0x14508E0u; /* (node, u8): flag 0x10 */

/* Eagles (the game's rule): type 49 is Eagle Rearm, and an Eagle is a type whose linked type (info + 200) is 49. A
 * cooldown starting on an Eagle gives every other Eagle in the list the same end; one starting on Eagle Rearm also
 * refills their uses. */
constexpr uint32_t kRvaCooldown = 0x135C2C0u;     /* PlayerHistory_StartStratagemCooldown(history, peer, slot, set
                                                   * start, seconds) */
constexpr uint32_t kRvaCooldownTime = 0x135C351u; /* mov rax, [game + kRvaGClock]; mov rcx, [rax + 0x18] */
constexpr uint32_t kRvaGClock = 0x3326348u;       /* pointer; +0x18 u64 the game's clock in microseconds */
constexpr uint32_t kRvaCooldownSystems = 0xB9A6D0u; /* PlayerHistory_SetStratagemCooldown(peer, slot, set start,
                                                     * seconds): the same for every PlayerHistory system (a network
                                                     * message, type 28's) */
constexpr uint32_t kRvaEaglesSpent = 0x66E580u; /* PlayerHistory_AllEagleUsesExhausted(_, player u32) -> 1: no Eagle in
                                                 * the list has uses left; an Eagle's use then starts Eagle Rearm by
                                                 * itself */
constexpr uint32_t kRvaEaglesUsed = 0x66D650u;  /* Loadout_HasSpentEagleUses(_, list) -> 1: an Eagle in the list is
                                                 * below its full uses */
constexpr uint32_t kRvaArmedQuery = 0x69FC60u;  /* (list, peer, row) -> 1: a record {+16 peer, +24 row, +1 0} of the
                                                 * system at [game + kRvaGArmed] names that row; the HUD row then shows
                                                 * state 2. The row is a list index (the stratagem in hand, and perhaps
                                                 * thrown), not a type */
constexpr uint32_t kRvaGArmed = 0x3326D98u;     /* pointer; +28 u32 count, +96 records of 40 bytes */

/* Parking (see "parking"): what the game asks about a list entry before it shows or takes it */
constexpr uint32_t kRvaAvailable = 0x66C920u;      /* (stratagems, list, row) -> 1: the entry can be used where the
                                                    * player is now (an objective's stratagem only in its objective's
                                                    * area, Eagle Rearm only with a spent Eagle...). Reads the entry's
                                                    * type and the list's player id (+0x9E8); the HUD row hides an entry
                                                    * without it (HudStratagemRow_Update, 0x183764B) and the input skips
                                                    * it (0x66C880) */
constexpr uint32_t kRvaStratagemsRead = 0x66D8F1u; /* mov rsi, [game + kRvaGStratagems] */
constexpr uint32_t kRvaGStratagems = 0x33266D0u;   /* pointer: what kRvaAvailable takes first */

/* Following the stratagem in hand (see "the stratagem in hand"): where the game keeps a list row past the frame */
constexpr uint32_t kRvaHandSet = 0x6A3560u;       /* (_, ball, {type, row, player}): a stratagem goes in hand. Its
                                                   * record (40 bytes, at the in-hand system's +96) gets the type +8,
                                                   * the peer +16 and the row +24; the record's twin (76 bytes, at the
                                                   * system's +80) the type +0, the row +4 and the player's u32 id +8.
                                                   * The row is what kRvaArmedQuery and the input's check (0x66D200)
                                                   * compare a list row with */
constexpr uint32_t kRvaHandSetTwin = 0x6A35E7u;   /* imul rsi, r14, 76; add rsi, [rdi + 80] */
constexpr uint32_t kRvaHandSetRow = 0x6A3655u;    /* mov rcx, [rdi + 96]; ...; mov eax, [r12 + 4]; mov [rbx + rcx + 24],
                                                   * eax */
constexpr uint32_t kRvaHandSetType = 0x6A3682u;   /* mov rcx, [rdi + 96]; ...; mov eax, [r12]; mov [rbx + rcx + 8],
                                                   * eax */
constexpr uint32_t kRvaHandSetFields = 0x6A36AEu; /* movsd xmm0, [r12]; ...; movsd [rsi], xmm0; mov eax, [r12 + 8]; mov
                                                   * [rsi + 8], eax */
constexpr uint32_t kRvaBallEnded = 0x66EE10u;     /* (_, player u32, {type, row, player}): a thrown stratagem ended
                                                   * without being activated. Reads the type of the list's entry `row`,
                                                   * stamps the time on that entry (+0x28: the HUD row then shows state
                                                   * 6 for 2 s) and sends the row */

/* The panel */
constexpr uint32_t kPanelSlots = 36544u;    /* the game's 4 slot widgets */
constexpr uint32_t kPanelShown = 55648u;    /* u64: the loadout record the panel shows */
constexpr uint32_t kPanelExpanded = 55672u; /* u8 */
constexpr uint32_t kPanelFocus = 55660u;    /* u32 focus index: 0-3 stratagems, 4 booster, 5-11 equipment, -1 none */
constexpr uint32_t kPanelPrevFocus = 55664u;
constexpr uint32_t kPanelBooster = 35576u; /* the booster box node, at (-35, 30) */
constexpr float kBoosterX = -35.0f;
constexpr uint32_t kNodeSizeX = 12u; /* floats: a node's size */
constexpr uint32_t kNodeSizeY = 16u;
constexpr float kPanelHeight = 140.0f; /* the panel's height as the game sets it, 113 more when expanded */
constexpr float kPanelHeightExpanded = 113.0f;
constexpr uint32_t kNodeContext = 248u; /* u64: the UI context a node takes when initialised */
constexpr uint32_t kWidgetSize = 0x12A8u;
constexpr uint32_t kWidgetState = 0x1288u; /* u16 state bits */
constexpr uint32_t kStateHover = 1u;
constexpr uint32_t kStateFocus = 2u;
constexpr uint32_t kStateLocked = 4u;
constexpr uint32_t kWidgetType = 0x128Cu; /* u32 stratagem type */

/* The card and the loadout screen */
constexpr uint32_t kCardPanel = 23416u;
constexpr uint32_t kCardRecord = 126448u;      /* u64: the card's loadout record, which LobbyCard_CommitAndBroadcast
                                                * commits into */
constexpr uint32_t kScreenPickerMode = 10264u; /* 10: stratagems */
constexpr uint32_t kScreenPickerSlot = 10268u;
constexpr uint32_t kCardMode = 112664u;   /* 0: the loadout panel (1: another view) */
constexpr uint32_t kLeaDisplacement = 3u; /* a lea's 32-bit displacement after its REX, opcode and ModRM bytes */
constexpr uint32_t kPickerStratagems = 10u;
constexpr uint32_t kPickerBoosters = 5u; /* the picker's close (0x146F3B0) sets the mode back to 0 */
constexpr uint32_t kModeMouse = 924372u;
constexpr uint32_t kModeVirtualCursor = 924373u;
constexpr uint32_t kCursor = 1520u;
constexpr uint32_t kInputEntries = 808u;
constexpr uint64_t kActionSelect = 0xA00000000ull;
constexpr int kNavToEquipment = 1;
constexpr int kNavLeft = 3;
constexpr int kNavRight = 4;
constexpr uint32_t kNavMoved = 3u; /* HandleNav's results */
constexpr uint32_t kNavOpenClick = 2u;
constexpr uint32_t kNavLeaveLeft = 4u;
constexpr uint32_t kNavLeaveRight = 5u;
constexpr int kNavDown = 2;
constexpr uint32_t kSoundMove = 3716460101u;
constexpr uint32_t kSoundSelect = 2736588357u;
constexpr uint32_t kSoundPicked = 2541040657u; /* the stratagem picker's, as it closes after a pick that filled the
                                                * slots (LoadoutScreen_PickerConfirm 0x146E0A0; its back button plays it
                                                * too) */
constexpr uint32_t kCommitTypes = 0xA14Cu;     /* where the commit reads the four types: kPanelSlots + kWidgetType */
constexpr float kSlotPitch = 85.0f;            /* 80 px widget + 5 px gap, as the game lays out its four */
constexpr float kSlotOrigin = 30.0f;
constexpr float kSlotInset = 5.0f; /* a slot widget draws 70 x 70, this far inside its 80 x 80 */
constexpr uint32_t kPerRow = 4u;   /* slots a row, as the game's own */

/* The fold strip (see "the fold strip"): a box, with a filled rectangle, a text and an outline in it, made the way the
 * game makes a slot widget's background (SlotWidget_Init 0x1892DB0: kind 5, its field at +272 set to -1, layer 12,
 * colour 0.141), the card's header text (LoadoutCard_BuildPanel: layer 14, colour 0.694) and a slot widget's outline
 * (the frame at widget + 1944: as large as the widget, so 5 px outside the background; layer 15; 2 px thick and 0.4
 * grey, 3 px and white or yellow on a hovered or focused slot; each side has a gap of 16 px in its middle). */
constexpr uint32_t kNodeKindBox = 1u;
constexpr uint32_t kNodeKindFill = 5u;
constexpr uint32_t kNodeFlags = 0u; /* u32: flag 4 is set while the node waits for its layout (the game's hover test
                                     * skips it) */
constexpr uint32_t kNodeUnplaced = 4u;
constexpr uint32_t kFillImage = 272u;   /* u32: -1, no image */
constexpr uint32_t kFrameBytes = 2456u; /* the game's frame: its box, six images and where they go */

constexpr uint32_t kFrameThickness = 2432u; /* float: how thick its lines are */
constexpr uint32_t kFrameSideGap = 2436u;   /* float: the gap in the middle of its left and right sides */
constexpr uint32_t kTextNodeSize = 1152u;   /* the row's name node: row + 8232 to row + 9384 */
constexpr uint32_t kStripFill = 272u;       /* the strip's memory: the box, the rectangle, the text, the frame */
constexpr auto kStripText = kStripFill + 280u;
constexpr auto kStripFrame = kStripText + kTextNodeSize;
constexpr auto kStripBytes = kStripFrame + kFrameBytes;
constexpr auto kStripFillWidth = 3.0f * kSlotPitch + 70.0f; /* from the first slot's drawn left edge to the fourth's
                                                             * right */
constexpr float kStripFillHeight = 20.0f;
constexpr auto kStripWidth = kStripFillWidth + 2.0f * kSlotInset; /* the box and the frame: as a slot's, 5 px outside */
constexpr auto kStripHeight = kStripFillHeight + 2.0f * kSlotInset;
constexpr float kStripSideGap = 6.0f; /* a slot's 16 px in 80, for the strip's 30 */
constexpr float kStripStep = 35.0f;   /* how far the strip moves the rows up: its height and the 5 px between two
                                       * slots */
constexpr float kFoldSeconds = 0.15f; /* how long the rows take to open and to close (collapse_animate) */
constexpr float kStripDrop = 20.0f;   /* how far the strip slides down as it goes out of use */
/* The count control (see "the count control") is a bar as wide as the strip, under it, of three outlined boxes 5 apart
 * like the slots: "-", the count, "+". Each is a box node with a filled rectangle, a text and a frame. */
constexpr float kCtlBtn = 50.0f;  /* the - and + boxes' width */
constexpr float kCtlStep = 35.0f; /* how far it moves the strip and the rows up */
constexpr uint32_t kCtlPartFill = 272u;
constexpr auto kCtlPartText = kCtlPartFill + 280u;
constexpr auto kCtlPartFrame = kCtlPartText + kTextNodeSize;
constexpr auto kCtlPartBytes = kCtlPartFrame + kFrameBytes;
#define CTL_PART(i) (272u + static_cast<uint32_t>(i) * kCtlPartBytes) /* after the bar's own box */
constexpr auto kCtlBytes = CTL_PART(3);
constexpr int kCtlMinusPart = 0;
constexpr int kCtlCountPart = 1;
constexpr int kCtlPlusPart = 2;
constexpr uint32_t kCtlEditMs = 1500u; /* a typed number goes in this long after its last digit, or at its second */
constexpr uint32_t kLayerCardFill = 12u;
constexpr uint32_t kLayerCardText = 14u;
constexpr uint32_t kLayerCardFrame = 15u;

/* The loadout record */
constexpr uint32_t kLoadoutSlots = 0x188u;
constexpr uint32_t kLoadoutSlot = 0x30u;
constexpr uint32_t kLoadoutCount = 0x788u;
constexpr uint32_t kLoadoutMax = 32u;
constexpr uint32_t kLoadoutSize = 2544u; /* the screen keeps its records 2544 bytes apart; the commit reads up to
                                          * +0x9E8 */

constexpr uint32_t kInfoVanilla = 150u; /* the types of the game's own info table (0..149) */
constexpr uint32_t kInfoMoved = 198u;   /* the least a table moved by HellForge holds: the game's 150 and room for 48
                                         * more */
constexpr uint32_t kInfoFlags = 128u;   /* the refresh shows a type only with bit 2 set here */

constexpr uint32_t kGameSlots = 4u;
/* The game holds the in-mission list in lists of 16, unchecked (research/audit-findings.md), and adds its own entries
 * to the picks (mission stratagems in front, linked ones like Eagle Rearm after). So the list never gets more than 16.
 * Past that the picks go in pages that take turns in it (see "pages"). The record holds 32 in all, picks and the
 * game's additions, and nothing in the game checks that: 20 picks leave room for 12 additions (the mission group up to
 * 6, linked types, boosters' and the mission's). */
constexpr uint32_t kMaxSlots = 20u;
constexpr auto kMaxExtra = kMaxSlots - kGameSlots;
constexpr uint32_t kGameListMax = 16u;  /* entries the game's lists hold: picks plus its own additions */
constexpr uint32_t kListSpare = 2u;     /* rows a page leaves free for what the mission grants later (its appends clamp
                                         * at 16) */
constexpr uint32_t kMinPage = 4u;       /* with fewer picks a page than this there are no pages and the guard trims */
constexpr uint32_t kParkFrom = 8u;      /* this many entries of the game's at ready-up, in a loadout that needs pages:
                                         * those the player can't use yet are parked (see "parking"). A mission of the
                                         * game's own has had 4 or 5; HellForge's level 11 (two missions in one) 11 */
constexpr uint32_t kParkEveryMs = 100u; /* how often the parked entries are asked about */
constexpr uint32_t kMaxPanels = 16u;

/* PlayerHistory: one entry per player, the in-mission list at +56 (the record's layout) */
constexpr uint32_t kHistoryCount = 184832u;
constexpr uint32_t kHistoryStride = 5776u;
constexpr uint32_t kHistoryList = 56u;
constexpr uint32_t kHistoryMax = 32u;
constexpr uint32_t kHudListOpen = 227088u; /* u8, what SetOpen sets */
constexpr uint32_t kHudRow0 = 272u;        /* the list's 16 rows (14176 bytes each); row 0 shows entry 0, at the top */

/* UI nodes (the label) */
constexpr uint32_t kNodeFirstChild = 224u; /* u64; the children are linked by kNodeNext, in address order */
constexpr uint32_t kNodeNext = 232u;
constexpr uint32_t kNodeParent = 240u;
constexpr uint32_t kTextCache = 272u;  /* u64 */
constexpr uint32_t kTextBuffer = 284u; /* UTF-8, 805 bytes; the game writes at most 804 */
constexpr uint32_t kTextMax = 804u;
constexpr uint32_t kTextStyleRow = 3u;
constexpr uint32_t kLayerRowText = 553u;

using RefreshFn = void (*)(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force);
using BuildPanelFn = uint32_t (*)(uint8_t* panel);
using CommitFn = void* (*)(uint8_t* panel, uint8_t* loadout);
using WidgetInitFn = uint64_t (*)(uint8_t* widget, uint64_t unused, uint8_t small);
using WidgetSetTypeFn = uint64_t (*)(uint8_t* widget, uint32_t type);
using NodeVec2Fn = void (*)(uint8_t* node, uint64_t xy);
using NodeInitFn = void (*)(uint8_t* node, uint32_t kind);
using FrameInitFn = void (*)(uint8_t* frame, uint16_t layer);
using NodeAddChildFn = uint64_t (*)(uint8_t* parent, uint8_t* child, uint64_t unused);
using SpecialModeFn = uint8_t (*)();
using HoverFn = uint64_t (*)(uint8_t* panel, uint64_t unused, uint8_t cursorOff);
using NavFn = uint64_t (*)(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t navOn);
using SetFocusFn = uint64_t (*)(uint8_t* panel, uint32_t index);
using SetSlotFn = void (*)(uint8_t* card, uint32_t slot, uint32_t stable);
using CommitBroadcastFn = uint64_t (*)(uint8_t* card, int64_t target);
using OpenPickerFn = double (*)(uint8_t* screen, uint64_t unused);
using ClosePickerFn = uint64_t (*)(uint8_t* screen, uint64_t unused);
using PickerInputFn = uint8_t (*)(uint8_t* screen, uint64_t input);
using StableToTypeFn = uint32_t (*)(uint32_t stable);
using PlaySoundFn = void (*)(uint64_t unused, uint32_t sound);
using InputIndexFn = uint32_t (*)(uint64_t action);
using NavDirFn = int32_t (*)(uint8_t* input);
using CursorOverFn = uint8_t (*)(uint8_t* cursor, uint8_t* node, uint64_t zero);
using ApplyStateFn = void (*)(uint8_t* widget);
using IsHoveredFn = uint8_t (*)(uint8_t* widget);
using AugmentFn = void (*)(uint8_t* record);
using LoadAssetsFn = void (*)(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra);
using ActivateFn = uint64_t (*)(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag);
using ResetFn = uint64_t (*)(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group);
using ListOpenFn = void (*)(uint8_t* hud, uint8_t open);
using CopyLoadoutFn = uint8_t* (*)(uint64_t unused, uint8_t* out, uint64_t peer);
using ListUpdateFn = void (*)(uint8_t* list, float a, uint32_t b, float c);
using NodeFn = void (*)(uint8_t* node);
using TextFontFn = void (*)(uint8_t* node, uint32_t style, uint32_t a, uint32_t b, float scale, uint8_t flag);
using TextReleaseFn = void (*)(uint64_t unused, uint64_t cache);
using NodeSetLayerFn = uint8_t (*)(uint8_t* node, uint16_t layer);
using NodeSetAlphaFn = void (*)(uint8_t* node, float alpha);
using NodeSetColorFn = void (*)(uint8_t* node, const float* rgb);
using NodeSetVisibleFn = void (*)(uint8_t* node, uint8_t visible);
using CooldownFn = void (*)(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t setStart, float seconds);
using CooldownSystemsFn = void (*)(uint64_t peer, uint32_t slot, uint8_t setStart, float seconds);
using EaglesSpentFn = uint8_t (*)(uint8_t* unused, uint32_t player);
using EaglesUsedFn = uint8_t (*)(uint8_t* unused, uint8_t* list);
using AvailableFn = uint8_t (*)(const uint8_t* stratagems, const uint8_t* list, uint32_t row);
using BallEndedFn = void (*)(uint64_t unused, uint32_t player, uint32_t* ball);

} // namespace mss
