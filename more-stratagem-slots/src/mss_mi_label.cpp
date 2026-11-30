// ---- the page label -----------------------------------------------------------------------------
#include "mss_mi_label.hpp"

#include "mss_game.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_state.hpp"

using globals::flashRows;
using globals::flashUntil;
using globals::hfGame;
using globals::inMission;
using globals::labelOk;
using globals::listSeen;
using globals::pager;
using globals::parkOk;
using globals::viewUntil;

namespace
{

// "page/pages" at the top right of the in-mission list, while it is open and the picks are in
// pages. A text node of the game's own kind, made the way a row makes its name and added as a child
// of the list's first row, kLabelY above its top right corner. All of it happens in the list's own
// update, on its thread. The UI's y grows upwards.
constexpr float kLabelX = 0.0f;
constexpr float kLabelY = 26.0f;
constexpr float kLabelAlpha = 0.7f; // the row names' (0x1835FEB)
constexpr uint32_t kLabelLists = 8u;

struct Label
{
    uint8_t* list;
    uint8_t* node;
    int logged;
};
Label labels[kLabelLists];
uint32_t labelNext;

int linked(const uint8_t* parent, const uint8_t* node)
{
    const uint8_t* child = *reinterpret_cast<uint8_t* const*>(parent + game::kNodeFirstChild);
    for (uint32_t steps = 0; child != nullptr && steps < 256;
         steps++, child = *reinterpret_cast<uint8_t* const*>(child + game::kNodeNext))
        if (child == node)
            return 1;
    return 0;
}

Label* findLabel(const uint8_t* list)
{
    for (uint32_t i = 0; i < kLabelLists; i++)
        if (labels[i].list == list)
            return &labels[i];
    return nullptr;
}

// Makes the label again when it is not in the first row's children, which happens after the list is
// built again (a row's init empties its children). An old node is never freed or reused for another
// list, since an old list still alive may have it in its children.
uint8_t* labelOf(uint8_t* list)
{
    uint8_t* row0 = list + game::kHudRow0;
    if (*reinterpret_cast<uint8_t* const*>(row0 + game::kNodeContext) == nullptr)
        return nullptr;
    Label* l = findLabel(list);
    if (l == nullptr)
    {
        uint8_t* node = static_cast<uint8_t*>(
            HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, game::kTextNodeSize));
        if (node == nullptr)
            return nullptr;
        l = &labels[labelNext++ % kLabelLists];
        l->list = list;
        l->node = node;
        l->logged = 0;
    }
    uint8_t* node = l->node;
    if (*reinterpret_cast<uint8_t* const*>(node + game::kNodeParent) == row0 && linked(row0, node))
        return node;

    static const float kColor[3] = {1.0f, 0.984f, 0.847f}; // the row names' (0x21E2D20, y z w)
    memset(node, 0, game::kTextNodeSize);
    game::textInit(node);
    // the font comes from the context: the list's
    memcpy(node + game::kNodeContext, row0 + game::kNodeContext, 8);
    game::textFont(node, game::kTextStyleRow, 1, 1, 1.0f, 0);
    game::nodeSetPosition(node, game::vec2(kLabelX, kLabelY));
    game::nodeSetPivot(node, game::vec2(1.0f, 1.0f));
    game::nodeSetAnchor(node, game::vec2(1.0f, 1.0f));
    game::nodeSetAlpha(node, kLabelAlpha);
    game::nodeSetColor(node, kColor);
    game::nodeSetLayer(node, game::kLayerRowText);
    game::nodeSetVisible(node, 0);
    game::nodeAddChild(row0, node, 0);
    l->logged = 0;
    LOG_ONCE(logs::kLabel,
             "page label made: list %p, first row %p, node %p, context %p",
             static_cast<void*>(list),
             static_cast<void*>(row0),
             static_cast<void*>(node),
             *reinterpret_cast<void* const*>(row0 + game::kNodeContext));
    return node;
}

// For testing a call-in across a page change. For some seconds after a change, each HUD row is
// logged when its type or state changes (state 3: being called in or flashing after).
constexpr uint32_t kRowStride = 14176u;
constexpr uint32_t kRowIndex = 14152u; // u32: the list entry it shows
constexpr uint32_t kRowType = 14156u;
constexpr uint32_t kRowState = 14168u;
constexpr uint32_t kRowFlash = 14084u;    // float seconds
constexpr uint32_t kRowCallLeft = 14104u; // float seconds
constexpr uint32_t kHudRows = 16u;

void logRows(const uint8_t* list)
{
    static uint32_t last[kHudRows][2];
    static uint64_t window;
    uint64_t now = game::clockNow();
    if (now == 0 || now >= viewUntil)
        return;
    int first = window != viewUntil; // the first frame after a change: every row of the list
    window = viewUntil;
    const uint8_t* local = pages::localList();
    uint32_t count = local != nullptr ? game::get32(local + game::kLoadoutCount) : kHudRows;
    if (first)
    {
        const uint8_t* record;
        int armed = hand::armedRow(&record);
        LOG_ONCE(
            logs::kRows,
            "HUD after the change: in-hand record's row %d (type %u), list +227100 %d, +227104 %d",
            armed + 1,
            record != nullptr ? game::get32(record + hand::kArmedType) : 0,
            static_cast<int>(game::get32(list + 227100u)),
            static_cast<int>(game::get32(list + 227104u)));
    }
    for (uint32_t r = 0; r < kHudRows && r < count; r++)
    {
        const uint8_t* row = list + game::kHudRow0 + r * kRowStride;
        uint32_t type = game::get32(row + kRowType);
        uint32_t state = game::get32(row + kRowState);
        float flash;
        float left;
        memcpy(&flash, row + kRowFlash, 4);
        memcpy(&left, row + kRowCallLeft, 4);
        int changed = last[r][0] != type || last[r][1] != state;
        last[r][0] = type;
        last[r][1] = state;
        if (!first && !changed)
            continue;
        LOG_ONCE(
            logs::kRows,
            "HUD row %u: entry %u, type %u, state %u, flash %d ms, call-in left %d ms (page %u)",
            r + 1,
            game::get32(row + kRowIndex) + 1,
            type,
            state,
            static_cast<int>(flash * 1000.0f),
            static_cast<int>(left * 1000.0f),
            pager.page + 1);
    }
}

// Asks the game about each parked entry, the way it asks about the list's own for the HUD rows, and
// from the same place (the HUD list's update): a copy of the local list that holds the parked
// entries instead. The game update (entry::gameTick) then puts them in the list or takes them out.
// Only while the list's update has someone to show, as the game's own rows are only then (it
// compares its third argument with a global first, 0x1834A1E: cmp r8d, [rip + ...]).
void parkAsk(uint32_t shown)
{
    static ULONGLONG last;
    static uint8_t copy[game::kLoadoutSize];
    uint32_t parks = pager.parks;
    if (!parkOk || !pager.active || parks == 0 || parks > game::kGameListMax || !inMission)
        return;
    const uint8_t* cmp = reinterpret_cast<const uint8_t*>(hfGame + rva::kListUpdate + 14);
    int32_t disp;
    memcpy(&disp, cmp + 3, 4);
    if (shown == game::get32(cmp + 7 + disp))
        return;
    ULONGLONG ms = GetTickCount64();
    if (ms - last < game::kParkEveryMs)
        return;
    last = ms;
    const uint8_t* list = pages::localList();
    const uint8_t* stratagems =
        *reinterpret_cast<const uint8_t* const*>(hfGame + rva::kGStratagems);
    if (list == nullptr || stratagems == nullptr)
        return;
    memcpy(copy, list, game::kLoadoutSize);
    memset(copy + game::kLoadoutSlots, 0, game::kGameListMax * game::kLoadoutSlot);
    for (uint32_t c = 0; c < parks; c++)
        memcpy(copy + game::kLoadoutSlots + c * game::kLoadoutSlot, pager.parkState[c], 8);
    game::put32(copy + game::kLoadoutCount, parks);
    for (uint32_t c = 0; c < parks; c++)
        if (!pager.parkGone[c] &&
            game::get32(copy + game::kLoadoutSlots + c * game::kLoadoutSlot) != 0)
            pager.parkWant[c] = game::available(stratagems, copy, c) != 0;
}

// What a HUD row keeps of the entry it showed before, after a change of the list:
//   its flash (row + kRowFlash): "being called in" held for 1.5 s after the entry's call-in ended.
//     While it is above 0, HudStratagemRow_Update keeps the row's state and only counts it down,
//     whatever entry the row shows by then. A row that had no entry also starts one, for an entry
//     called in at any time before (seen in game, 0.2.0);
//   its linger (row + kRowLinger): the row stays shown with the list closed for 2 or 3 s after its
//     state changed from "on cooldown" to "ready", or from "in hand" or "being called in" to
//     another. An entry on cooldown replaced by one that is ready looks like that change: the new
//     entry showed by itself, with its code, after the list closed.
// The rows that show another entry lose both, before and after the list's update, in every list
// that updates within hand::kFlashLiveMs of the change. More than one list can come by, and the
// states take some updates to settle.
constexpr uint32_t kRowLinger = 14080u; // float seconds
void settleRows(uint8_t* list)
{
    LONG rows = flashRows;
    if (rows == 0 || list == nullptr)
        return;
    if (GetTickCount64() > static_cast<ULONGLONG>(flashUntil))
    {
        InterlockedAnd(&flashRows, ~rows);
        return;
    }
    for (uint32_t r = 0; r < kHudRows; r++)
    {
        uint8_t* row = list + game::kHudRow0 + r * kRowStride;
        uint32_t entry = game::get32(row + kRowIndex);
        float flash;
        float linger;
        memcpy(&flash, row + kRowFlash, 4);
        memcpy(&linger, row + kRowLinger, 4);
        if (entry >= game::kGameListMax || ((rows >> entry) & 1) == 0)
            continue;
        if (flash > 0.0f)
        {
            LOG_ONCE(logs::kHud,
                     "HUD row %u (entry %u, state %u): its flash of %d ms cleared after the change",
                     r + 1,
                     entry + 1,
                     game::get32(row + kRowState),
                     static_cast<int>(flash * 1000.0f));
            memset(row + kRowFlash, 0, 4);
        }
        if (linger > 0.0f)
        {
            LOG_ONCE(
                logs::kHud,
                "HUD row %u (entry %u, state %u): its linger of %d ms cleared after the change",
                r + 1,
                entry + 1,
                game::get32(row + kRowState),
                static_cast<int>(linger * 1000.0f));
            memset(row + kRowLinger, 0, 4);
        }
    }
}

} // namespace

namespace globals
{

int labelOk; // the label's code matched and its hook is in

} // namespace globals

namespace label
{

void setText(uint8_t* node, const char* text)
{
    char* now = reinterpret_cast<char*>(node) + game::kTextBuffer;
    if (strcmp(now, text) == 0)
        return;
    lstrcpynA(now, text, game::kTextMax);
    uint64_t cache = game::get64(node + game::kTextCache);
    if (cache != 0)
    {
        game::textRelease(0, cache);
        memset(node + game::kTextCache, 0, 8);
    }
    game::textChanged(node);
    game::nodeLayout(node);
}

void listUpdateHook(uint8_t* list, float a, uint32_t b, float c)
{
    settleRows(list);
    original::listUpdate(list, a, b, c);
    settleRows(list);
    parkAsk(b);
    if (list != nullptr && list[game::kHudListOpen] != 0)
        InterlockedExchange64(&listSeen, static_cast<LONG64>(GetTickCount64()));
    if (list != nullptr && pager.active)
        logRows(list);
    if (list == nullptr || !labelOk)
        return;
    int show = pager.active && pager.pages >= 2 && list[game::kHudListOpen] != 0;
    if (!show)
    {
        Label* l = findLabel(list);
        if (l != nullptr &&
            game::get64(l->node + game::kNodeParent) ==
                static_cast<uint64_t>(reinterpret_cast<uintptr_t>(list + game::kHudRow0)))
            game::nodeSetVisible(l->node, 0);
        return;
    }
    uint8_t* node = labelOf(list);
    if (node == nullptr)
        return;
    char text[24];
    wsprintfA(text, "%u/%u", pager.page + 1, pager.pages);
    setText(node, text);
    game::nodeSetVisible(node, 1);
    Label* l = findLabel(list);
    if (l != nullptr && l->logged < 2)
    {
        // the second frame too: the size comes from the layout
        l->logged++;
        float size[2];
        float row[2];
        memcpy(size, node + game::kNodeSizeX, 8);
        memcpy(row, list + game::kHudRow0 + game::kNodeSizeX, 8);
        LOG_ONCE(logs::kLabel,
                 "page label shows \"%s\": its size %d x %d, the first row's %d x %d",
                 text,
                 static_cast<int>(size[0]),
                 static_cast<int>(size[1]),
                 static_cast<int>(row[0]),
                 static_cast<int>(row[1]));
    }
}

} // namespace label
