// ---- the extra widgets (continued) --------------------------------------------------------------
#include "mss_lo_widgets.hpp"

#include "mss_game.hpp"
#include "mss_lo_count.hpp"
#include "mss_lo_focus.hpp"
#include "mss_lo_panels.hpp"
#include "mss_lo_strip.hpp"
#include "mss_state.hpp"

using globals::extra;
using globals::hfGame;
using globals::lateHooks;

namespace
{

// Builds the extra widgets the way LoadoutCard_BuildPanel builds the game's four. A node takes a UI
// context when it is initialised (node + 248). Extras that did not get the game's four's are not
// linked. Built lazily, at another time than the screen's build, they might not get it.
void buildExtras(panels::Panel* p, const char* how)
{
    p->stripBuilt = p->stripOk = p->stripFocus = p->stripHover = 0;
    p->extra = extra; // the count now; recount follows it while the card is up
    p->rows = (panels::slotCount(p) - 1) / game::kPerRow;
    uint64_t want = game::get64(p->panel + game::kPanelSlots + game::kNodeContext);
    for (uint32_t k = 0; k < game::kMaxExtra; k++)
    {
        uint8_t* w = panels::extraWidget(p, k);
        game::widgetInit(w, 0, 0);
        uint64_t got = game::get64(w + game::kNodeContext);
        if (got != want)
        {
            LOG_ONCE(
                logs::kBuild,
                "panel %p (%s): the extra slots got UI context %llx, the game's slots have %llx; not shown",
                static_cast<void*>(p->panel),
                how,
                static_cast<unsigned long long>(got),
                static_cast<unsigned long long>(want));
            p->failed = 1;
            return;
        }
    }
    for (uint32_t k = 0; k < game::kMaxExtra; k++)
    {
        uint8_t* w = panels::extraWidget(p, k); // placed by placeSlots
        game::nodeSetPivot(w, 0);
        game::nodeSetAnchor(w, 0);
        game::nodeAddChild(p->panel, w, 0);
    }
    p->built = 1;
    p->failed = 0;
    p->focus = p->hover = p->pickRow = -1;
    LOG_ONCE(logs::kBuild,
             "panel %p (%s): %u extra slots linked, UI context %llx",
             static_cast<void*>(p->panel),
             how,
             p->extra,
             static_cast<unsigned long long>(want));
    p->folded = 1; // a new loadout screen's cards start folded
    p->clickWas = 0;
    strip::build(p, want, how);
    control::build(p, want, how);
    // a new panel starts at its fold, without moving there
    p->foldPos = strip::isFolded(p) ? 0.0f : 1.0f;
    p->foldTick = 0;
}

// The game's four and the booster box move up by the rows shown under them. The UI's y grows
// upwards, from the panel's bottom. The strip has the place at the bottom, and hidden rows go far
// to the right. While the fold moves (strip::foldOpen), a row under the game's four is at its place
// once they have passed half of it, fading in until they have passed all of it. Nothing cuts a row
// off, so it cannot slide out from behind the strip. The fade is the alpha of the widget's box,
// which SlotWidget_ApplyState sets too (1.0, or 0.5 for a locked slot) at each change of the slot's
// state; it is set here again at each step.
// pickRow >= 0 means the stratagem picker is open on a slot of that row. The card then shows that
// row alone, at the game's row's usual place (the rest of the panel is behind the card's header).
constexpr float kHideX = 4000.0f;

// Would the refresh show this type? (its own filter: a known type with the flag, not 77 or 90 in
// the special mode)
int isShown(uint32_t type)
{
    const uint8_t* info = game::stratagemInfo(type);
    if (info == nullptr || (info[game::kInfoFlags] & 2) == 0)
        return 0;
    if ((type == 77 || type == 90) && game::specialMode())
        return 0;
    return 1;
}

} // namespace

namespace panels
{

// The panel taller by the rows it shows under the game's four, and by the strip (the card's frame
// follows the panel's height when the card updates; the equipment row is anchored to the panel's
// top, so it moves up with it). The game sets the height in loadout::buildPanelHook and in every
// refresh that runs, so this follows both.
void fit(Panel* p)
{
    uint8_t* panel = p->panel;
    float want = game::kPanelHeight +
                 (panel[game::kPanelExpanded] ? game::kPanelHeightExpanded : 0.0f) +
                 strip::foldOpen(p) * static_cast<float>(p->rows) * game::kSlotPitch +
                 strip::slideIn(p) * game::kStripStep + (p->ctlShown ? game::kCtlStep : 0.0f);
    float width;
    float height;
    memcpy(&width, panel + game::kNodeSizeX, 4);
    memcpy(&height, panel + game::kNodeSizeY, 4);
    if (height != want)
        game::nodeSetSize(panel, game::vec2(width, want));
}
void placeSlots(Panel* p, int pickRow)
{
    p->pickRow = pickRow;
    // rows under the game's four that have room, and a part of one
    float open = strip::foldOpen(p) * static_cast<float>(p->rows);
    p->ctlShown = control::isShown(p);
    float ctl = p->ctlShown ? game::kCtlStep : 0.0f;
    float strip = strip::slideIn(p);
    float base = game::kSlotOrigin + ctl + strip * game::kStripStep;
    for (uint32_t slot = 0; slot < slotCount(p); slot++)
    {
        int row = static_cast<int>(slot / game::kPerRow);
        uint8_t* w = slot < game::kGameSlots ? gameSlot(p->panel, slot)
                                             : extraWidget(p, slot - game::kGameSlots);
        float x = game::kSlotOrigin + static_cast<float>(slot % game::kPerRow) * game::kSlotPitch;
        float y = base + (row == 0 ? open : static_cast<float>(static_cast<int>(p->rows) - row)) *
                             game::kSlotPitch;
        float fade = 1.0f;
        if (pickRow >= 0)
        {
            if (row == pickRow)
                y = game::kSlotOrigin;
            else
                x += kHideX;
        }
        else if (row > 0)
        {
            fade = (open - static_cast<float>(static_cast<int>(p->rows) - row)) * 2.0f - 1.0f;
            fade = fade < 0.0f ? 0.0f : fade > 1.0f ? 1.0f : fade;
            if (fade == 0.0f)
                x += kHideX;
        }
        game::nodeSetPosition(w, game::vec2(x, y));
        if (row > 0 && p->stripBuilt)
            game::nodeSetAlpha(w, fade * (focus::isLocked(w) ? 0.5f : 1.0f));
    }
    for (uint32_t k = p->extra; k < game::kMaxExtra; k++) // past the count: out of sight
        game::nodeSetPosition(extraWidget(p, k),
                              game::vec2(game::kSlotOrigin + kHideX, game::kSlotOrigin));
    float boosterX = game::kBoosterX;
    float boosterY = base + open * game::kSlotPitch;
    if (pickRow >= 0)
    {
        if (pickRow == 0)
            boosterY = game::kSlotOrigin;
        else
            boosterX += kHideX;
    }
    game::nodeSetPosition(p->panel + game::kPanelBooster, game::vec2(boosterX, boosterY));
    // sliding down and fading as it goes out of use, the other way as it comes in
    if (p->stripBuilt)
    {
        int gone = pickRow >= 0 || strip == 0.0f;
        game::nodeSetPosition(
            p->strip,
            game::vec2(game::kSlotOrigin + (gone ? kHideX : 0.0f),
                       game::kSlotOrigin + ctl - (1.0f - strip) * game::kStripDrop));
        game::nodeSetAlpha(p->strip, strip);
    }
    if (p->ctlOk)
        game::nodeSetPosition(
            p->ctl,
            game::vec2(game::kSlotOrigin + (p->ctlShown ? 0.0f : kHideX), game::kSlotOrigin));
    fit(p);
    strip::draw(p); // its text says which way the fold goes
    control::draw(p);
}

// The screen's local card. Its place is read from the game's code at each use: a mod that makes
// room for more cards moves them and rewrites the code that addresses them, after this mod has
// started (Complex Operations' build for eight players puts them at screen + 0x2789A8).
uint8_t* localCard(uint8_t* screen)
{
    int32_t offset;
    memcpy(&offset,
           reinterpret_cast<const void*>(hfGame + rva::kScreenCards + game::kLeaDisplacement),
           4);
    return screen + offset;
}

// One row shows while the picker picks a stratagem (the target's) or a booster (the game's four,
// with the booster box), all of them otherwise.
void syncPickLayout(uint8_t* screen)
{
    uint8_t* card = localCard(screen);
    Panel* p = find(card + game::kCardPanel);
    if (p == nullptr || !p->built)
        return;
    int want = -1;
    uint32_t mode = game::get32(screen + game::kScreenPickerMode);
    if (mode == game::kPickerStratagems && game::get32(card + game::kCardMode) == 0)
    {
        uint32_t target = game::get32(screen + game::kScreenPickerSlot);
        if (target < slotCount(p))
            want = static_cast<int>(target / game::kPerRow);
    }
    else if (mode == game::kPickerBoosters && game::get32(card + game::kCardMode) == 0)
        want = 0;
    if (want != p->pickRow)
        placeSlots(p, want);
    strip::syncFold(p); // the picker's move on to an extra slot unfolds (loadout::closePickerHook)
}

// Builds a panel's extra slots at its first sight since its build. nullptr when it has none. A card
// built at 4 stays the game's until its next build, whatever the count does in between. A panel
// with no entry was built before the hooks. It gets the count now (the first screen comes after
// them anyway), or nothing after late hooks, as its screen may be up already.
Panel* ready(uint8_t* panel, const char* how)
{
    Panel* p = find(panel);
    if (p == nullptr)
    {
        if (lateHooks)
        {
            if (lateHooks)
                LOG_ONCE(
                    logs::kBuild,
                    "panel %p (%s): built before the loadout hooks went in; its extra slots come at its "
                    "next build",
                    static_cast<void*>(panel),
                    how);
            return nullptr;
        }
        p = add(panel);
        if (p != nullptr)
            p->buildExtra = extra;
    }
    if (p == nullptr)
        return nullptr;
    if (!p->built && !p->failed)
    {
        buildExtras(p, how);
        if (p->built)
            placeSlots(p, -1);
    }
    return p->built ? p : nullptr;
}

} // namespace panels

namespace game
{

// A type's info row from the table the game uses, or nullptr. The lea names the table: the game's
// own, of kInfoVanilla types, unless a mod adds stratagems. Then HellForge has moved it (and
// patched the lea) to one with room for kInfoMoved types (0.4) or more (0.5: 1,024 more than the
// game's), and rva::kGStratagemRows holds how many it has. 0.5 keeps that number there; on 0.4 the
// game sets it back to 149 when it loads its stratagem settings again.
const uint8_t* stratagemInfo(uint32_t type)
{
    const uint8_t* lea = reinterpret_cast<const uint8_t*>(hfGame + rva::kCooldownTable);
    int32_t disp;
    memcpy(&disp, lea + 3, 4);
    const uint8_t* const* table = reinterpret_cast<const uint8_t* const*>(lea + 7 + disp);
    uint32_t types = kInfoVanilla;
    if (reinterpret_cast<uintptr_t>(table) != hfGame + rva::kStratagemInfo)
    {
        types = get32(reinterpret_cast<const uint8_t*>(hfGame + rva::kGStratagemRows));
        if (types < kInfoMoved)
            types = kInfoMoved;
    }
    return type != 0 && type < types ? table[type] : nullptr;
}

} // namespace game

namespace panels
{

// The record's shown entries after the first four, the way the refresh counts them: each one's
// index into the record, at most `limit`.
uint32_t extraEntries(const uint8_t* loadout, uint32_t* index, uint32_t* countOut, uint32_t limit)
{
    uint32_t count = game::get32(loadout + game::kLoadoutCount);
    uint32_t shown = 0;
    uint32_t found = 0;
    if (count > game::kLoadoutMax)
        count = game::kLoadoutMax;
    for (uint32_t j = 0; j < count && found < limit; j++)
    {
        if (!isShown(game::get32(loadout + game::kLoadoutSlots + j * game::kLoadoutSlot)))
            continue;
        if (shown++ < game::kGameSlots)
            continue; // one of the game's four
        index[found++] = j;
    }
    if (countOut != nullptr)
        *countOut = count;
    return found;
}

} // namespace panels
