/* ---- the page label ---------------------------------------------------------------------------------------------- */
#include "mss_mi_label.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_hand.hpp"

namespace mss
{

/* "page/pages" at the top right of the in-mission list, while it is open and the picks are in pages. A text node of
 * the game's own kind, made the way a row makes its name and added as a child of the list's first row, kLabelY above
 * its top right corner. All of it happens in the list's own update, on its thread. The UI's y grows upwards. */
constexpr float kLabelX = 0.0f;
constexpr float kLabelY = 26.0f;
constexpr float kLabelAlpha = 0.7f; /* the row names' (0x1835FEB) */
constexpr uint32_t kLabelLists = 8u;

struct Label { uint8_t* list; uint8_t* node; int logged; };
static Label g_labels[kLabelLists];
static uint32_t g_labelNext;
int g_labelOk; /* the label's code matched and its hook is in */

static int linked(const uint8_t* parent, const uint8_t* node)
{
    const uint8_t* child = *reinterpret_cast<uint8_t* const*>(parent + kNodeFirstChild);
    for (uint32_t steps = 0; child != nullptr && steps < 256;
         steps++, child = *reinterpret_cast<uint8_t* const*>(child + kNodeNext))
        if (child == node) return 1;
    return 0;
}

static Label* findLabel(const uint8_t* list)
{
    for (uint32_t i = 0; i < kLabelLists; i++)
        if (g_labels[i].list == list) return &g_labels[i];
    return nullptr;
}

/* Makes the label again when it is not in the first row's children, which happens after the list is built again (a
 * row's init empties its children). An old node is never freed or reused for another list, since an old list still
 * alive may have it in its children. */
static uint8_t* labelOf(uint8_t* list)
{
    uint8_t* row0 = list + kHudRow0;
    if (*reinterpret_cast<uint8_t* const*>(row0 + kNodeContext) == nullptr) return nullptr;
    Label* l = findLabel(list);
    if (l == nullptr)
    {
        uint8_t* node = static_cast<uint8_t*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, kTextNodeSize));
        if (node == nullptr) return nullptr;
        l = &g_labels[g_labelNext++ % kLabelLists];
        l->list = list;
        l->node = node;
        l->logged = 0;
    }
    uint8_t* node = l->node;
    if (*reinterpret_cast<uint8_t* const*>(node + kNodeParent) == row0 && linked(row0, node)) return node;

    static const float kColor[3] = { 1.0f, 0.984f, 0.847f }; /* the row names' (0x21E2D20, y z w) */
    memset(node, 0, kTextNodeSize);
    textInit(node);
    memcpy(node + kNodeContext, row0 + kNodeContext, 8); /* the font comes from the context: the list's */
    textFont(node, kTextStyleRow, 1, 1, 1.0f, 0);
    nodeSetPosition(node, vec2(kLabelX, kLabelY));
    nodeSetPivot(node, vec2(1.0f, 1.0f));
    nodeSetAnchor(node, vec2(1.0f, 1.0f));
    nodeSetAlpha(node, kLabelAlpha);
    nodeSetColor(node, kColor);
    nodeSetLayer(node, kLayerRowText);
    nodeSetVisible(node, 0);
    nodeAddChild(row0, node, 0);
    l->logged = 0;
    LOG_ONCE(kLogLabel, "page label made: list %p, first row %p, node %p, context %p", static_cast<void*>(list),
             static_cast<void*>(row0), static_cast<void*>(node), *reinterpret_cast<void* const*>(row0 + kNodeContext));
    return node;
}

void labelText(uint8_t* node, const char* text)
{
    char* now = reinterpret_cast<char*>(node) + kTextBuffer;
    if (strcmp(now, text) == 0) return;
    lstrcpynA(now, text, kTextMax);
    uint64_t cache = get64(node + kTextCache);
    if (cache != 0)
    {
        textRelease(0, cache);
        memset(node + kTextCache, 0, 8);
    }
    textChanged(node);
    nodeLayout(node);
}

/* For testing a call-in across a page change. For some seconds after a change, each HUD row is logged when its type
 * or state changes (state 3: being called in or flashing after). */
constexpr uint32_t kRowStride = 14176u;
constexpr uint32_t kRowIndex = 14152u; /* u32: the list entry it shows */
constexpr uint32_t kRowType = 14156u;
constexpr uint32_t kRowState = 14168u;
constexpr uint32_t kRowFlash = 14084u;    /* float seconds */
constexpr uint32_t kRowCallLeft = 14104u; /* float seconds */
constexpr uint32_t kHudRows = 16u;

static void logRows(const uint8_t* list)
{
    static uint32_t last[kHudRows][2];
    static uint64_t window;
    uint64_t now = clockNow();
    if (now == 0 || now >= g_viewUntil) return;
    int first = window != g_viewUntil; /* the first frame after a change: every row of the list */
    window = g_viewUntil;
    const uint8_t* local = localList();
    uint32_t count = local != nullptr ? get32(local + kLoadoutCount) : kHudRows;
    if (first)
    {
        const uint8_t* record;
        int armed = armedRow(&record);
        LOG_ONCE(kLogRows, "HUD after the change: in-hand record's row %d (type %u), list +227100 %d, +227104 %d", armed + 1,
                 record != nullptr ? get32(record + kArmedType) : 0, static_cast<int>(get32(list + 227100u)),
                 static_cast<int>(get32(list + 227104u)));
    }
    for (uint32_t r = 0; r < kHudRows && r < count; r++)
    {
        const uint8_t* row = list + kHudRow0 + r * kRowStride;
        uint32_t type = get32(row + kRowType), state = get32(row + kRowState);
        float flash, left;
        memcpy(&flash, row + kRowFlash, 4);
        memcpy(&left, row + kRowCallLeft, 4);
        int changed = last[r][0] != type || last[r][1] != state;
        last[r][0] = type;
        last[r][1] = state;
        if (!first && !changed) continue;
        LOG_ONCE(kLogRows, "HUD row %u: entry %u, type %u, state %u, flash %d ms, call-in left %d ms (page %u)", r + 1,
                 get32(row + kRowIndex) + 1, type, state, static_cast<int>(flash * 1000.0f),
                 static_cast<int>(left * 1000.0f), g_pager.page + 1);
    }
}

/* Asks the game about each parked entry, the way it asks about the list's own for the HUD rows, and from the same
 * place (the HUD list's update): a copy of the local list that holds the parked entries instead. The game update
 * (gameTick) then puts them in the list or takes them out. Only while the list's update has someone to show, as the game's
 * own rows are only then (it compares its third argument with a global first, 0x1834A1E: cmp r8d, [rip + ...]). */
static void parkAsk(uint32_t shown)
{
    static ULONGLONG last;
    static uint8_t copy[kLoadoutSize];
    uint32_t parks = g_pager.parks;
    if (!g_parkOk || !g_pager.active || parks == 0 || parks > kGameListMax || !g_inMission) return;
    const uint8_t* cmp = reinterpret_cast<const uint8_t*>(game + kRvaListUpdate + 14);
    int32_t disp;
    memcpy(&disp, cmp + 3, 4);
    if (shown == get32(cmp + 7 + disp)) return;
    ULONGLONG ms = GetTickCount64();
    if (ms - last < kParkEveryMs) return;
    last = ms;
    const uint8_t* list = localList();
    const uint8_t* stratagems = *reinterpret_cast<const uint8_t* const*>(game + kRvaGStratagems);
    if (list == nullptr || stratagems == nullptr) return;
    memcpy(copy, list, kLoadoutSize);
    memset(copy + kLoadoutSlots, 0, kGameListMax * kLoadoutSlot);
    for (uint32_t c = 0; c < parks; c++) memcpy(copy + kLoadoutSlots + c * kLoadoutSlot, g_pager.parkState[c], 8);
    put32(copy + kLoadoutCount, parks);
    for (uint32_t c = 0; c < parks; c++)
        if (!g_pager.parkGone[c] && get32(copy + kLoadoutSlots + c * kLoadoutSlot) != 0)
            g_pager.parkWant[c] = g_available(stratagems, copy, c) != 0;
}

/* What a HUD row keeps of the entry it showed before, after a change of the list:
 *   its flash (row + kRowFlash): "being called in" held for 1.5 s after the entry's call-in ended. While it is above 0,
 *     HudStratagemRow_Update keeps the row's state and only counts it down, whatever entry the row shows by then. A
 *     row that had no entry also starts one, for an entry called in at any time before (seen in game, 0.2.0);
 *   its linger (row + kRowLinger): the row stays shown with the list closed for 2 or 3 s after its state changed from
 *     "on cooldown" to "ready", or from "in hand" or "being called in" to another. An entry on cooldown replaced by
 *     one that is ready looks like that change: the new entry showed by itself, with its code, after the list closed.
 * The rows that show another entry lose both, before and after the list's update, in every list that updates within
 * kFlashLiveMs of the change. More than one list can come by, and the states take some updates to settle. */
constexpr uint32_t kRowLinger = 14080u; /* float seconds */
static void settleRows(uint8_t* list)
{
    LONG rows = g_flashRows;
    if (rows == 0 || list == nullptr) return;
    if (GetTickCount64() > static_cast<ULONGLONG>(g_flashUntil))
    {
        InterlockedAnd(&g_flashRows, ~rows);
        return;
    }
    for (uint32_t r = 0; r < kHudRows; r++)
    {
        uint8_t* row = list + kHudRow0 + r * kRowStride;
        uint32_t entry = get32(row + kRowIndex);
        float flash, linger;
        memcpy(&flash, row + kRowFlash, 4);
        memcpy(&linger, row + kRowLinger, 4);
        if (entry >= kGameListMax || ((rows >> entry) & 1) == 0) continue;
        if (flash > 0.0f)
        {
            LOG_ONCE(kLogHud, "HUD row %u (entry %u, state %u): its flash of %d ms cleared after the change", r + 1,
                     entry + 1, get32(row + kRowState), static_cast<int>(flash * 1000.0f));
            memset(row + kRowFlash, 0, 4);
        }
        if (linger > 0.0f)
        {
            LOG_ONCE(kLogHud, "HUD row %u (entry %u, state %u): its linger of %d ms cleared after the change", r + 1,
                     entry + 1, get32(row + kRowState), static_cast<int>(linger * 1000.0f));
            memset(row + kRowLinger, 0, 4);
        }
    }
}

void listUpdateHook(uint8_t* list, float a, uint32_t b, float c)
{
    settleRows(list);
    g_listUpdate(list, a, b, c);
    settleRows(list);
    parkAsk(b);
    if (list != nullptr && list[kHudListOpen] != 0)
        InterlockedExchange64(&g_listSeen, static_cast<LONG64>(GetTickCount64()));
    if (list != nullptr && g_pager.active) logRows(list);
    if (list == nullptr || !g_labelOk) return;
    int show = g_pager.active && g_pager.pages >= 2 && list[kHudListOpen] != 0;
    if (!show)
    {
        Label* l = findLabel(list);
        if (l != nullptr &&
            get64(l->node + kNodeParent) == static_cast<uint64_t>(reinterpret_cast<uintptr_t>(list + kHudRow0)))
            nodeSetVisible(l->node, 0);
        return;
    }
    uint8_t* node = labelOf(list);
    if (node == nullptr) return;
    char text[24];
    wsprintfA(text, "%u/%u", g_pager.page + 1, g_pager.pages);
    labelText(node, text);
    nodeSetVisible(node, 1);
    Label* l = findLabel(list);
    if (l != nullptr && l->logged < 2)
    {
        /* the second frame too: the size comes from the layout */
        l->logged++;
        float size[2], row[2];
        memcpy(size, node + kNodeSizeX, 8);
        memcpy(row, list + kHudRow0 + kNodeSizeX, 8);
        LOG_ONCE(kLogLabel, "page label shows \"%s\": its size %d x %d, the first row's %d x %d", text,
                 static_cast<int>(size[0]), static_cast<int>(size[1]), static_cast<int>(row[0]),
                 static_cast<int>(row[1]));
    }
}

int gameFocused()
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    if (window != nullptr) GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

} // namespace mss
