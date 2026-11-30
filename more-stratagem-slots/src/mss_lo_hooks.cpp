// ---- hooks --------------------------------------------------------------------------------------
#include "mss_lo_hooks.hpp"

#include "mod-kit/hmk_input.hpp"
#include "mss_game.hpp"
#include "mss_lo_count.hpp"
#include "mss_lo_focus.hpp"
#include "mss_lo_panels.hpp"
#include "mss_lo_remote.hpp"
#include "mss_lo_strip.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_state.hpp"

using globals::commitCard;
using globals::extra;
using globals::fakePanel;
using globals::hfGame;
using globals::picked;
using globals::pickingScreen;
using globals::savedEntries;
using globals::scratch;
using globals::slots;
using panels::Panel;

namespace
{

int inBroadcast; // inside commitAgain's commit

// Called after a refresh that ran.
void checkCount(uint8_t* panel, const uint8_t* loadout)
{
    if (game::commitBroadcast == nullptr || loadout == nullptr || inBroadcast)
        return;
    Panel* p = panels::find(panel);
    // not seen built, or its extras failed
    if (p == nullptr || (!p->built && p->buildExtra != 0))
        return;
    uint8_t* card = panel - game::kCardPanel;
    if (game::get64(card + game::kCardRecord) !=
        static_cast<uint64_t>(reinterpret_cast<uintptr_t>(loadout)))
        return; // not the record the commit writes
    if (remote::recordPeer(loadout) == 0)
    {
        LOG_ONCE(logs::kTrim,
                 "panel %p: its record %p names no player; a lower count is not cut down here",
                 static_cast<void*>(panel),
                 static_cast<const void*>(loadout));
        return;
    }
    if (!loadout::localRecord(loadout))
        return; // another player's card
    uint32_t limit = p->built ? p->extra : 0;
    uint32_t index[game::kMaxExtra];
    uint32_t found = panels::extraEntries(loadout, index, nullptr, game::kMaxExtra);
    if (found <= limit)
        return;
    LOG_ONCE(
        logs::kTrim,
        "panel %p: its record %p holds %u picks after the first four, the card has %u slots for them: "
        "committed again",
        static_cast<void*>(panel),
        static_cast<const void*>(loadout),
        found,
        limit);
    commitCard = card;
}

// Runs from the card's hover, so inside the card's update, where the picker's own commit runs too.
void commitAgain(uint8_t* panel)
{
    uint8_t* card = panel - game::kCardPanel;
    if (commitCard != card)
        return;
    commitCard = nullptr;
    inBroadcast = 1;
    game::commitBroadcast(card, -1);
    inBroadcast = 0;
    LOG_ONCE(logs::kTrim,
             "panel %p: committed again for the count (%u slots)",
             static_cast<void*>(panel),
             slots);
}

// Appends an entry for each type through the game's own commit, which gives it its uses (base +
// ship upgrades). Stops at `slots` entries in all.
uint32_t appendTypes(
    uint8_t* loadout, uint32_t count, const uint32_t* types, uint32_t n, uint32_t slots)
{
    for (uint32_t first = 0; first < n && count < slots; first += game::kGameSlots)
    {
        int any = 0;
        for (uint32_t i = 0; i < game::kGameSlots; i++)
        {
            uint32_t type = first + i < n ? types[first + i] : 0;
            game::put32(fakePanel + game::kCommitTypes + i * game::kWidgetSize, type);
            any |= type != 0;
        }
        if (!any)
            continue;
        memcpy(scratch, loadout, game::kLoadoutSize);
        original::commit(fakePanel, scratch);
        uint32_t made = game::get32(scratch + game::kLoadoutCount);
        for (uint32_t i = 0; i < made && i < game::kGameSlots && count < slots; i++, count++)
            memcpy(loadout + game::kLoadoutSlots + count * game::kLoadoutSlot,
                   scratch + game::kLoadoutSlots + i * game::kLoadoutSlot,
                   game::kLoadoutSlot);
    }
    return count;
}

// Up and down stay in the same column. Left and right leave the card at a row's ends, as they do
// from the game's row. The strip is under the last slot of every column, and up from it goes back
// into the column the focus came down. kNavPass leaves the move to the game.
constexpr uint32_t kNavPass = 0xFFu;
uint64_t rowNav(Panel* p, int32_t dir)
{
    uint8_t* panel = p->panel;
    int folded = strip::isFolded(p);
    if (p->stripFocus)
    {
        if (dir == game::kNavDown)
            return 0; // nothing under it
        if (dir == game::kNavToEquipment)
        {
            uint32_t col = p->stripColumn;
            game::playSound(0, game::kSoundMove);
            uint32_t last = panels::slotCount(p) - 1;
            if (!folded) // the column's last slot that can take the focus
                for (uint32_t slot = last - (last - col) % game::kPerRow; slot >= game::kGameSlots;
                     slot -= game::kPerRow)
                    if (!focus::isLocked(panels::extraWidget(p, slot - game::kGameSlots)))
                    {
                        focus::setExtra(p, static_cast<int>(slot - game::kGameSlots));
                        return game::kNavMoved;
                    }
            focus::clear(p);
            original::setFocus(panel, col);
            return game::kNavMoved;
        }
        if (dir == game::kNavLeft || dir == game::kNavRight)
        {
            game::playSound(0, game::kSoundMove);
            focus::clear(p);
            original::setFocus(panel, 0xFFFFFFFFu);
            return dir == game::kNavRight ? game::kNavLeaveRight : game::kNavLeaveLeft;
        }
        return kNavPass;
    }
    if (p->focus < 0)
    {
        uint32_t focus = game::get32(panel + game::kPanelFocus);
        if (dir != game::kNavDown || focus >= game::kGameSlots)
            return kNavPass;
        uint32_t k = focus + game::kPerRow - game::kGameSlots; // the slot under it
        if (!folded && k < p->extra && !focus::isLocked(panels::extraWidget(p, k)))
        {
            game::playSound(0, game::kSoundMove);
            focus::setExtra(p, static_cast<int>(k));
            return game::kNavMoved;
        }
        if (!p->stripOk)
            return kNavPass;
        game::playSound(0, game::kSoundMove);
        p->stripColumn = focus;
        focus::setStrip(p);
        return game::kNavMoved;
    }
    uint32_t slot = game::kGameSlots + static_cast<uint32_t>(p->focus);
    uint32_t col = slot % game::kPerRow;
    if (dir == game::kNavDown || dir == game::kNavToEquipment)
    {
        int up = dir == game::kNavToEquipment;
        if (!up && slot + game::kPerRow >= panels::slotCount(p)) // the column's last slot
        {
            if (!p->stripOk)
                return 0;
            game::playSound(0, game::kSoundMove);
            p->stripColumn = col;
            focus::setStrip(p);
            return game::kNavMoved;
        }
        game::playSound(0, game::kSoundMove);
        if (up && slot < 2 * game::kPerRow) // from the row under the game's four, up into them
        {
            focus::clear(p);
            original::setFocus(panel, col);
        }
        else
            focus::setExtra(p,
                            static_cast<int>(up ? slot - game::kPerRow : slot + game::kPerRow) -
                                static_cast<int>(game::kGameSlots));
        return game::kNavMoved;
    }
    if (dir == game::kNavLeft || dir == game::kNavRight)
    {
        int right = dir == game::kNavRight;
        int edge =
            right ? (col + 1 == game::kPerRow || slot + 1 >= panels::slotCount(p)) : col == 0;
        game::playSound(0, game::kSoundMove);
        if (!edge)
        {
            focus::setExtra(p, p->focus + (right ? 1 : -1));
            return game::kNavMoved;
        }
        focus::clear(p);
        original::setFocus(panel, 0xFFFFFFFFu);
        return right ? game::kNavLeaveRight : game::kNavLeaveLeft;
    }
    return kNavPass;
}

} // namespace

namespace loadout
{

uint32_t buildPanelHook(uint8_t* panel)
{
    uint32_t result = original::buildPanel(panel);
    Panel* p = panels::find(panel);
    if (p == nullptr)
        p = panels::add(panel); // at 4 too, its entry says it was built at 4
    // the build reset the children, so relink the extras
    if (p != nullptr)
        p->built = p->failed = p->stripOk = 0;
    // the old screen's focus is gone (panels::buildExtras sets these too, but not for a card at 4)
    if (p != nullptr)
    {
        p->focus = p->hover = p->pickRow = -1;
        p->stripFocus = p->stripHover = 0;
    }
    if (p != nullptr)
        p->remoteSeen = 0xFFFFFFFFu; // and another player's card fills again
    if (p != nullptr)
        p->buildExtra = extra; // the count this card keeps until its next build
    commitCard = nullptr; // a commit asked for on the last screen waits for this screen's refresh
    panels::ready(panel, "panel build");
    return result;
}

// ---- the count's changes on the local card ------------------------------------------------------

// The loadout record keeps what was committed into it. When the count went down, the local card's
// record may hold more picks after the first four than the card has slots, and they would go to the
// mission without the player ever seeing them. The local card is then committed again at its next
// hover, as the game does after a pick (LobbyCard_CommitAndBroadcast: the card's slots into its
// record, and the loadout to the other players). The profile keeps its own copy until the player's
// next pick saves it, and the next loadout screen cuts that again.

int localRecord(const uint8_t* loadout)
{
    uint64_t peer = remote::recordPeer(loadout);
    uint64_t local = game::localPeer();
    return peer != 0 && peer == local;
}

void refreshHook(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force)
{
    // The refresh returns early when nothing changed. The extras are up to date then too, once they
    // exist.
    Panel* known = panels::find(panel);
    int runs = force || known == nullptr || !known->built ||
               game::get64(panel + game::kPanelShown) !=
                   static_cast<uint64_t>(reinterpret_cast<uintptr_t>(loadout)) ||
               panel[game::kPanelExpanded] != expanded;
    // Shown for the first time, the game puts the focus on its first slot itself (without
    // SetFocus).
    if (known != nullptr && known->built && game::get64(panel + game::kPanelShown) == 0 &&
        (known->focus >= 0 || known->stripFocus))
    {
        if (known->focus >= 0)
            focus::setState(panels::extraWidget(known, static_cast<uint32_t>(known->focus)),
                            game::kStateFocus,
                            0);
        known->focus = -1;
        known->stripFocus = 0;
        strip::draw(known);
    }
    original::refresh(panel, loadout, expanded, force);
    if (!runs)
    {
        strip::syncFold(known); // folded or unfolded on another card, or by the picker
        return;
    }
    Panel* p = panels::ready(panel, "first refresh");
    if (p != nullptr)
    {
        strip::syncFold(p);
        panels::fit(p); // the refresh set the game's height again
        remote::fillExtras(p, loadout);
    }
    checkCount(panel, loadout);
}

void* commitHook(uint8_t* panel, uint8_t* loadout)
{
    // The game's commit wipes the record's entries. Keep the extra ones first, in case this panel
    // has no extra slots to take them from (they would be lost from the profile at the next save
    // otherwise).
    uint32_t index[game::kMaxExtra];
    uint32_t saved = 0;
    uint32_t before = 0;
    if (loadout != nullptr)
    {
        saved = panels::extraEntries(loadout, index, &before, game::kMaxExtra);
        for (uint32_t k = 0; k < saved; k++)
            memcpy(savedEntries + k * game::kLoadoutSlot,
                   loadout + game::kLoadoutSlots + index[k] * game::kLoadoutSlot,
                   game::kLoadoutSlot);
    }

    void* result = original::commit(panel, loadout);
    if (loadout == nullptr)
        return result;
    uint32_t count = game::get32(loadout + game::kLoadoutCount);
    uint32_t gameCount = count;
    if (count > game::kLoadoutMax)
        return result;

    Panel* p = panels::find(panel);
    const char* from;
    uint32_t limit; // the picks after the first four the record keeps
    if (p != nullptr && p->built)
    {
        uint32_t types[game::kMaxExtra];
        for (uint32_t k = 0; k < p->extra; k++)
            types[k] = game::get32(panels::extraWidget(p, k) + game::kWidgetType);
        count = appendTypes(loadout, count, types, p->extra, panels::slotCount(p));
        limit = p->extra;
        from = "the extra slots";
    }
    else
    {
        // The card's count at its build (none at 4), or the count now for a card the hooks did not
        // see built.
        uint32_t allowed = p != nullptr ? p->buildExtra : extra;
        limit = 0;
        for (uint32_t k = 0; k < saved && k < allowed && count < game::kGameSlots + allowed;
             k++, count++, limit++)
            memcpy(loadout + game::kLoadoutSlots + count * game::kLoadoutSlot,
                   savedEntries + k * game::kLoadoutSlot,
                   game::kLoadoutSlot);
        from = "the record (no extra slots on this panel)";
    }
    // The lobby broadcast commits into a copy of its own first and packs that copy into lists of 16
    // without a check:
    // the copy gets the first 16 (the card's own record, its second commit, keeps them all).
    const NT_TIB* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    int onStack =
        reinterpret_cast<uintptr_t>(loadout) >= reinterpret_cast<uintptr_t>(tib->StackLimit) &&
        reinterpret_cast<uintptr_t>(loadout) < reinterpret_cast<uintptr_t>(tib->StackBase);
    if (count > game::kGameListMax &&
        (onStack || reinterpret_cast<uintptr_t>(__builtin_return_address(0)) ==
                        hfGame + rva::kBroadcastReturn))
    {
        memset(loadout + game::kLoadoutSlots + game::kGameListMax * game::kLoadoutSlot,
               0,
               static_cast<size_t>(count - game::kGameListMax) * game::kLoadoutSlot);
        LOG_ONCE(logs::kGuard,
                 "lobby broadcast: its copy %p gets the first 16 of %u",
                 static_cast<void*>(loadout),
                 count);
        count = game::kGameListMax;
    }
    game::put32(loadout + game::kLoadoutCount, count);
    if (count > gameCount)
    {
        char list[game::kMaxExtra * 24] = "";
        for (uint32_t j = gameCount; j < count; j++)
        {
            char one[24];
            wsprintfA(one,
                      " %u:%u",
                      game::get32(loadout + game::kLoadoutSlots + j * game::kLoadoutSlot),
                      game::get32(loadout + game::kLoadoutSlots + j * game::kLoadoutSlot + 4));
            lstrcatA(list, one);
        }
        LOG_ONCE(
            logs::kCommit,
            "commit panel %p into %p: %u before, the game wrote %u, %u after, from %s; type:uses%s",
            static_cast<void*>(panel),
            static_cast<void*>(loadout),
            before,
            gameCount,
            count,
            from,
            list);
    }
    return result;
}

// Any focus change the game makes takes the focus off the extra slot or the strip.
uint64_t setFocusHook(uint8_t* panel, uint32_t index)
{
    Panel* p = panels::find(panel);
    if (p != nullptr)
        focus::clear(p);
    return original::setFocus(panel, index);
}

// Runs the game's own test of its widgets, then the same test of the extra slots. With the virtual
// cursor the game only draws hover (no index), and so do the extra slots. The strip is tested the
// way the game tests the booster box (a box of its own too), on the local player's card only. While
// the strip waits for its layout it keeps the hover it had, because drawing it hovered changes its
// frame and the strip would lose the hover that changed it.
uint64_t hoverHook(uint8_t* panel, uint64_t unused, uint8_t cursorOff)
{
    uint64_t result = original::hover(panel, unused, cursorOff);
    if (commitCard != nullptr)
        commitAgain(panel);
    Panel* p = panels::find(panel);
    if (p == nullptr || !p->built)
        return result;
    if (p->extra != extra)
        panels::recount(p);
    panels::syncState(p);
    remote::sync(p);
    int mousePath = !(game::inputModes()[game::kModeVirtualCursor] || cursorOff);
    uint8_t* cursor = *reinterpret_cast<uint8_t**>(hfGame + rva::kGCursor) + game::kCursor;
    p->hover = -1;
    for (uint32_t k = 0; k < p->extra; k++)
    {
        uint8_t* w = panels::extraWidget(p, k);
        if (mousePath)
        {
            if (game::isHovered(w))
                p->hover = static_cast<int>(k);
        }
        else
            focus::setState(w, game::kStateHover, !cursorOff && game::cursorOver(cursor, w, 0));
    }
    if (p->stripOk)
    {
        // Another player's card takes no input of the game's, so its strip is tested whenever the
        // mouse is in use and its click is read here.
        int local = panel[game::kPanelExpanded] != 0;
        int can = local ? !cursorOff
                        : game::inputModes()[game::kModeMouse] &&
                              !game::inputModes()[game::kModeVirtualCursor];
        int over = can && p->pickRow < 0 &&
                   ((game::get32(p->strip + game::kNodeFlags) & game::kNodeUnplaced) != 0
                        ? p->stripHover
                        : game::cursorOver(cursor, p->strip, 0));
        if (over != p->stripHover)
        {
            // the sound a slot plays as the mouse comes onto it (0x18936D0)
            if (over)
                game::playSound(0, game::kSoundMove);
            p->stripHover = over;
            strip::draw(p);
        }
        if (!local)
        {
            int down = hmk::input::gameFocused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && !p->clickWas && over)
                strip::toggleFold(p);
            p->clickWas = down;
        }
    }
    if (p->ctlShown)
        control::update(p, cursor, cursorOff);
    strip::syncFold(p); // after the tests, which set a slot's state and with it its alpha
    return result;
}

// Clicks on an extra slot and on the strip, the select button on the strip, and the controller's
// moves (rowNav). The game takes the select button the same way: on the local player's card, the
// mouse's on what it is over and the controller's on what has the focus. game::kNavMoved is its
// "handled, nothing to open".
uint64_t navHook(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t navOn)
{
    Panel* p = panels::find(panel);
    if (p == nullptr || !p->built)
        return original::nav(panel, input, unused, navOn);
    if (panel[game::kPanelExpanded] && game::isPressed(input, game::kActionSelect))
    {
        int mouse = game::inputModes()[game::kModeMouse];
        if (mouse && p->hover >= 0)
        {
            game::playSound(0, game::kSoundSelect);
            focus::setExtra(p, p->hover);
            LOG_ONCE(logs::kPick,
                     "click on extra slot %d",
                     p->focus + static_cast<int>(game::kGameSlots) + 1);
            return game::kNavOpenClick;
        }
        if (p->stripOk && p->pickRow < 0 && (mouse ? p->stripHover : p->stripFocus))
        {
            strip::toggleFold(p);
            return game::kNavMoved;
        }
        if (mouse && p->ctlShown && control::click(p))
            return game::kNavMoved;
    }
    if (navOn)
    {
        uint64_t moved = rowNav(p, game::navDir(input));
        if (moved != kNavPass)
            return moved;
    }
    // On the select button with an extra slot focused, the game sees its slot 4 focused and opens
    // the picker in stratagem mode. openPickerHook below retargets it.
    return original::nav(panel, input, unused, navOn);
}

double openPickerHook(uint8_t* screen, uint64_t unused)
{
    // Read before the call because the open itself may touch the card's focus.
    Panel* p = panels::find(panels::localCard(screen) + game::kCardPanel);
    int focus = p != nullptr && p->built ? p->focus : -1;
    double result = original::openPicker(screen, unused);
    if (focus >= 0 && game::get32(screen + game::kScreenPickerMode) == game::kPickerStratagems)
    {
        game::put32(screen + game::kScreenPickerSlot,
                    game::kGameSlots + static_cast<uint32_t>(focus));
        if (p->focus != focus)
            focus::setExtra(p, focus);
        LOG_ONCE(logs::kPick,
                 "picker opened on extra slot %d",
                 focus + static_cast<int>(game::kGameSlots) + 1);
    }
    panels::syncPickLayout(screen);
    return result;
}

uint8_t pickerInputHook(uint8_t* screen, uint64_t input)
{
    uint8_t* outer = pickingScreen;
    int outerPicked = picked;
    pickingScreen = screen;
    picked = 0;
    uint8_t result = original::pickerInput(screen, input);
    pickingScreen = outer;
    picked = outerPicked;
    panels::syncPickLayout(screen); // a pick may have moved the picker on to another row's slot
    return result;
}

// A pick into slot 5 and up goes into the extra widget, and the commit that follows puts it in the
// record. The game's network message for one slot is not sent for these. The commit's caller sends
// the whole loadout.
void setSlotHook(uint8_t* card, uint32_t slot, uint32_t stable)
{
    if (pickingScreen != nullptr)
        picked = 1;
    Panel* p = slot < game::kGameSlots ? nullptr : panels::find(card + game::kCardPanel);
    if (slot < game::kGameSlots ||
        slot >= (p != nullptr && p->built ? panels::slotCount(p) : slots))
    {
        original::setSlot(card, slot, stable); // the game's own, which ignores slot 4 and up
        return;
    }
    if (p == nullptr || !p->built)
        return;
    // The picker never sets a locked slot or stable id 0, but another mod calling the setter (a
    // preset) might. A locked slot stays empty, and 0 empties the slot, as the refresh does with
    // type 0.
    uint8_t* w = panels::extraWidget(p, slot - game::kGameSlots);
    if (focus::isLocked(w))
        return;
    uint32_t type = stable != 0 ? game::stableToType(stable) : 0;
    game::widgetSetType(w, type);
    LOG_ONCE(logs::kPick, "slot %u set to type %u (stable id %u)", slot + 1, type, stable);
}

// After a pick the game moves on to an empty one of its four, or closes the picker when they are
// full. The picker then moves to an empty extra slot. Not on the back button's close (no slot was
// set) or another view of the card.
uint64_t closePickerHook(uint8_t* screen, uint64_t unused)
{
    uint8_t* card = panels::localCard(screen);
    if (screen == pickingScreen && picked &&
        game::get32(screen + game::kScreenPickerMode) == game::kPickerStratagems &&
        game::get32(card + game::kCardMode) == 0)
    {
        Panel* p = panels::find(card + game::kCardPanel);
        if (p != nullptr && p->built)
            for (uint32_t k = 0; k < p->extra; k++)
            {
                uint8_t* w = panels::extraWidget(p, k);
                if (game::get32(w + game::kWidgetType) != 0 || focus::isLocked(w))
                    continue;
                game::put32(screen + game::kScreenPickerSlot, game::kGameSlots + k);
                p->folded = 0; // the picks from here on are in rows the fold hides, so unfold
                focus::setExtra(p, static_cast<int>(k));
                LOG_ONCE(logs::kPick, "picker moves on to extra slot %u", k + game::kGameSlots + 1);
                panels::syncPickLayout(screen);
                return 0;
            }
    }
    uint64_t result = original::closePicker(screen, unused);
    panels::syncPickLayout(screen);
    return result;
}

} // namespace loadout
