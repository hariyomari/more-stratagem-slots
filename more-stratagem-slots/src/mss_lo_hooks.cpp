/* ---- hooks ------------------------------------------------------------------------------------------------------- */
#include "mss_lo_hooks.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_panels.hpp"
#include "mss_lo_strip.hpp"
#include "mss_lo_count.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_lo_remote.hpp"
#include "mss_lo_focus.hpp"
#include "mss_mi_pages.hpp"
#include "mod-kit/hmk_input.hpp"

namespace mss
{

static int g_inBroadcast; /* inside commitAgain's commit */

uint32_t buildPanelHook(uint8_t* panel)
{
    uint32_t result = g_buildPanel(panel);
    Panel* p = findPanel(panel);
    if (p == nullptr) p = addPanel(panel); /* at 4 too, its entry says it was built at 4 */
    if (p != nullptr) p->built = p->failed = p->stripOk = 0; /* the build reset the children, so relink the extras */
    if (p != nullptr) /* the old screen's focus is gone (buildExtras sets these too, but not for a card at 4) */
    {
        p->focus = p->hover = p->pickRow = -1;
        p->stripFocus = p->stripHover = 0;
    }
    if (p != nullptr) p->remoteSeen = 0xFFFFFFFFu; /* and another player's card fills again */
    if (p != nullptr) p->buildExtra = g_extra; /* the count this card keeps until its next build */
    g_commitCard = nullptr; /* a commit asked for on the last screen waits for this screen's refresh */
    readyPanel(panel, "panel build");
    return result;
}

/* ---- the count's changes on the local card ----------------------------------------------------------------------- */

/* The loadout record keeps what was committed into it. When the count went down, the local card's record may hold more
 * picks after the first four than the card has slots, and they would go to the mission without the player ever seeing
 * them. The local card is then committed again at its next hover, as the game does after a pick
 * (LobbyCard_CommitAndBroadcast: the card's slots into its record, and the loadout to the other players). The profile
 * keeps its own copy until the player's next pick saves it, and the next loadout screen cuts that again. */

int localRecord(const uint8_t* loadout)
{
    uint64_t peer = recordPeer(loadout), local = localPeer();
    return peer != 0 && peer == local;
}

/* Called after a refresh that ran. */
static void checkCount(uint8_t* panel, const uint8_t* loadout)
{
    if (commitBroadcast == nullptr || loadout == nullptr || g_inBroadcast) return;
    Panel* p = findPanel(panel);
    if (p == nullptr || (!p->built && p->buildExtra != 0)) return; /* not seen built, or its extras failed */
    uint8_t* card = panel - kCardPanel;
    if (get64(card + kCardRecord) != static_cast<uint64_t>(reinterpret_cast<uintptr_t>(loadout)))
        return; /* not the record the commit writes */
    if (recordPeer(loadout) == 0)
    {
        LOG_ONCE(kLogTrim, "panel %p: its record %p names no player; a lower count is not cut down here",
                 static_cast<void*>(panel), static_cast<const void*>(loadout));
        return;
    }
    if (!localRecord(loadout)) return; /* another player's card */
    uint32_t limit = p->built ? p->extra : 0, index[kMaxExtra];
    uint32_t found = extraEntries(loadout, index, nullptr, kMaxExtra);
    if (found <= limit) return;
    LOG_ONCE(kLogTrim, "panel %p: its record %p holds %u picks after the first four, the card has %u slots for them: "
             "committed again", static_cast<void*>(panel), static_cast<const void*>(loadout), found, limit);
    g_commitCard = card;
}

/* Runs from the card's hover, so inside the card's update, where the picker's own commit runs too. */
static void commitAgain(uint8_t* panel)
{
    uint8_t* card = panel - kCardPanel;
    if (g_commitCard != card) return;
    g_commitCard = nullptr;
    g_inBroadcast = 1;
    commitBroadcast(card, -1);
    g_inBroadcast = 0;
    LOG_ONCE(kLogTrim, "panel %p: committed again for the count (%u slots)", static_cast<void*>(panel), g_slots);
}

void refreshHook(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force)
{
    /* The refresh returns early when nothing changed. The extras are up to date then too, once they exist. */
    Panel* known = findPanel(panel);
    int runs = force || known == nullptr || !known->built ||
               get64(panel + kPanelShown) != static_cast<uint64_t>(reinterpret_cast<uintptr_t>(loadout)) ||
               panel[kPanelExpanded] != expanded;
    /* Shown for the first time, the game puts the focus on its first slot itself (without SetFocus). */
    if (known != nullptr && known->built && get64(panel + kPanelShown) == 0 && (known->focus >= 0 || known->stripFocus))
    {
        if (known->focus >= 0) setState(extraWidget(known, static_cast<uint32_t>(known->focus)), kStateFocus, 0);
        known->focus = -1;
        known->stripFocus = 0;
        stripDraw(known);
    }
    g_refresh(panel, loadout, expanded, force);
    if (!runs)
    {
        syncFold(known); /* folded or unfolded on another card, or by the picker */
        return;
    }
    Panel* p = readyPanel(panel, "first refresh");
    if (p != nullptr)
    {
        syncFold(p);
        fitPanel(p); /* the refresh set the game's height again */
        fillExtras(p, loadout);
    }
    checkCount(panel, loadout);
}

/* Appends an entry for each type through the game's own commit, which gives it its uses (base + ship upgrades). Stops
 * at `slots` entries in all. */
static uint32_t appendTypes(uint8_t* loadout, uint32_t count, const uint32_t* types, uint32_t n, uint32_t slots)
{
    for (uint32_t first = 0; first < n && count < slots; first += kGameSlots)
    {
        int any = 0;
        for (uint32_t i = 0; i < kGameSlots; i++)
        {
            uint32_t type = first + i < n ? types[first + i] : 0;
            put32(g_fakePanel + kCommitTypes + i * kWidgetSize, type);
            any |= type != 0;
        }
        if (!any) continue;
        memcpy(g_scratch, loadout, kLoadoutSize);
        g_commit(g_fakePanel, g_scratch);
        uint32_t made = get32(g_scratch + kLoadoutCount);
        for (uint32_t i = 0; i < made && i < kGameSlots && count < slots; i++, count++)
            memcpy(loadout + kLoadoutSlots + count * kLoadoutSlot, g_scratch + kLoadoutSlots + i * kLoadoutSlot,
                   kLoadoutSlot);
    }
    return count;
}

void* commitHook(uint8_t* panel, uint8_t* loadout)
{
    /* The game's commit wipes the record's entries. Keep the extra ones first, in case this panel has no extra slots
     * to take them from (they would be lost from the profile at the next save otherwise). */
    uint32_t index[kMaxExtra], saved = 0, before = 0;
    if (loadout != nullptr)
    {
        saved = extraEntries(loadout, index, &before, kMaxExtra);
        for (uint32_t k = 0; k < saved; k++)
            memcpy(g_saved + k * kLoadoutSlot, loadout + kLoadoutSlots + index[k] * kLoadoutSlot, kLoadoutSlot);
    }

    void* result = g_commit(panel, loadout);
    if (loadout == nullptr) return result;
    uint32_t count = get32(loadout + kLoadoutCount), gameCount = count;
    if (count > kLoadoutMax) return result;

    Panel* p = findPanel(panel);
    const char* from;
    uint32_t limit; /* the picks after the first four the record keeps */
    if (p != nullptr && p->built)
    {
        uint32_t types[kMaxExtra];
        for (uint32_t k = 0; k < p->extra; k++) types[k] = get32(extraWidget(p, k) + kWidgetType);
        count = appendTypes(loadout, count, types, p->extra, panelSlots(p));
        limit = p->extra;
        from = "the extra slots";
    }
    else
    {
        /* The card's count at its build (none at 4), or the count now for a card the hooks did not see built. */
        uint32_t allowed = p != nullptr ? p->buildExtra : g_extra;
        limit = 0;
        for (uint32_t k = 0; k < saved && k < allowed && count < kGameSlots + allowed; k++, count++, limit++)
            memcpy(loadout + kLoadoutSlots + count * kLoadoutSlot, g_saved + k * kLoadoutSlot, kLoadoutSlot);
        from = "the record (no extra slots on this panel)";
    }
    /* The lobby broadcast commits into a copy of its own first and packs that copy into lists of 16 without a check:
     * the copy gets the first 16 (the card's own record, its second commit, keeps them all). */
    const NT_TIB* tib = reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    int onStack = reinterpret_cast<uintptr_t>(loadout) >= reinterpret_cast<uintptr_t>(tib->StackLimit) &&
                  reinterpret_cast<uintptr_t>(loadout) < reinterpret_cast<uintptr_t>(tib->StackBase);
    if (count > kGameListMax &&
        (onStack || reinterpret_cast<uintptr_t>(__builtin_return_address(0)) == game + kRvaBroadcastReturn))
    {
        memset(loadout + kLoadoutSlots + kGameListMax * kLoadoutSlot, 0,
               static_cast<size_t>(count - kGameListMax) * kLoadoutSlot);
        LOG_ONCE(kLogGuard, "lobby broadcast: its copy %p gets the first 16 of %u", static_cast<void*>(loadout), count);
        count = kGameListMax;
    }
    put32(loadout + kLoadoutCount, count);
    if (count > gameCount)
    {
        char list[kMaxExtra * 24] = "";
        for (uint32_t j = gameCount; j < count; j++)
        {
            char one[24];
            wsprintfA(one, " %u:%u", get32(loadout + kLoadoutSlots + j * kLoadoutSlot),
                      get32(loadout + kLoadoutSlots + j * kLoadoutSlot + 4));
            lstrcatA(list, one);
        }
        LOG_ONCE(kLogCommit, "commit panel %p into %p: %u before, the game wrote %u, %u after, from %s; type:uses%s",
                 static_cast<void*>(panel), static_cast<void*>(loadout), before, gameCount, count, from, list);
    }
    return result;
}

/* Any focus change the game makes takes the focus off the extra slot or the strip. */
uint64_t setFocusHook(uint8_t* panel, uint32_t index)
{
    Panel* p = findPanel(panel);
    if (p != nullptr) unfocusExtra(p);
    return g_setFocus(panel, index);
}

/* Runs the game's own test of its widgets, then the same test of the extra slots. With the virtual cursor the game
 * only draws hover (no index), and so do the extra slots. The strip is tested the way the game tests the booster box
 * (a box of its own too), on the local player's card only. While the strip waits for its layout it keeps the hover it
 * had, because drawing it hovered changes its frame and the strip would lose the hover that changed it. */
uint64_t hoverHook(uint8_t* panel, uint64_t unused, uint8_t cursorOff)
{
    uint64_t result = g_hover(panel, unused, cursorOff);
    if (g_commitCard != nullptr) commitAgain(panel);
    Panel* p = findPanel(panel);
    if (p == nullptr || !p->built) return result;
    if (p->extra != g_extra) recount(p);
    syncState(p);
    remoteCards(p);
    int mousePath = !(inputModes()[kModeVirtualCursor] || cursorOff);
    uint8_t* cursor = *reinterpret_cast<uint8_t**>(game + kRvaGCursor) + kCursor;
    p->hover = -1;
    for (uint32_t k = 0; k < p->extra; k++)
    {
        uint8_t* w = extraWidget(p, k);
        if (mousePath)
        {
            if (isHovered(w)) p->hover = static_cast<int>(k);
        }
        else
            setState(w, kStateHover, !cursorOff && cursorOver(cursor, w, 0));
    }
    if (p->stripOk)
    {
        /* Another player's card takes no input of the game's, so its strip is tested whenever the mouse is in use and
         * its click is read here. */
        int local = panel[kPanelExpanded] != 0;
        int can = local ? !cursorOff : inputModes()[kModeMouse] && !inputModes()[kModeVirtualCursor];
        int over = can && p->pickRow < 0 &&
                   ((get32(p->strip + kNodeFlags) & kNodeUnplaced) != 0 ? p->stripHover :
                    cursorOver(cursor, p->strip, 0));
        if (over != p->stripHover)
        {
            if (over) playSound(0, kSoundMove); /* the sound a slot plays as the mouse comes onto it (0x18936D0) */
            p->stripHover = over;
            stripDraw(p);
        }
        if (!local)
        {
            int down = hmk::gameFocused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && !p->clickWas && over) toggleFold(p);
            p->clickWas = down;
        }
    }
    if (p->ctlShown) ctlUpdate(p, cursor, cursorOff);
    syncFold(p); /* after the tests, which set a slot's state and with it its alpha */
    return result;
}

/* Up and down stay in the same column. Left and right leave the card at a row's ends, as they do from the game's row.
 * The strip is under the last slot of every column, and up from it goes back into the column the focus came down.
 * kNavPass leaves the move to the game. */
constexpr uint32_t kNavPass = 0xFFu;
static uint64_t rowNav(Panel* p, int32_t dir)
{
    uint8_t* panel = p->panel;
    int folded = isFolded(p);
    if (p->stripFocus)
    {
        if (dir == kNavDown) return 0; /* nothing under it */
        if (dir == kNavToEquipment)
        {
            uint32_t col = p->stripColumn;
            playSound(0, kSoundMove);
            uint32_t last = panelSlots(p) - 1;
            if (!folded) /* the column's last slot that can take the focus */
                for (uint32_t slot = last - (last - col) % kPerRow; slot >= kGameSlots; slot -= kPerRow)
                    if (!isLocked(extraWidget(p, slot - kGameSlots)))
                    {
                        focusExtra(p, static_cast<int>(slot - kGameSlots));
                        return kNavMoved;
                    }
            unfocusExtra(p);
            g_setFocus(panel, col);
            return kNavMoved;
        }
        if (dir == kNavLeft || dir == kNavRight)
        {
            playSound(0, kSoundMove);
            unfocusExtra(p);
            g_setFocus(panel, 0xFFFFFFFFu);
            return dir == kNavRight ? kNavLeaveRight : kNavLeaveLeft;
        }
        return kNavPass;
    }
    if (p->focus < 0)
    {
        uint32_t focus = get32(panel + kPanelFocus);
        if (dir != kNavDown || focus >= kGameSlots) return kNavPass;
        uint32_t k = focus + kPerRow - kGameSlots; /* the slot under it */
        if (!folded && k < p->extra && !isLocked(extraWidget(p, k)))
        {
            playSound(0, kSoundMove);
            focusExtra(p, static_cast<int>(k));
            return kNavMoved;
        }
        if (!p->stripOk) return kNavPass;
        playSound(0, kSoundMove);
        p->stripColumn = focus;
        focusStrip(p);
        return kNavMoved;
    }
    uint32_t slot = kGameSlots + static_cast<uint32_t>(p->focus), col = slot % kPerRow;
    if (dir == kNavDown || dir == kNavToEquipment)
    {
        int up = dir == kNavToEquipment;
        if (!up && slot + kPerRow >= panelSlots(p)) /* the column's last slot */
        {
            if (!p->stripOk) return 0;
            playSound(0, kSoundMove);
            p->stripColumn = col;
            focusStrip(p);
            return kNavMoved;
        }
        playSound(0, kSoundMove);
        if (up && slot < 2 * kPerRow) /* from the row under the game's four, up into them */
        {
            unfocusExtra(p);
            g_setFocus(panel, col);
        }
        else
            focusExtra(p, static_cast<int>(up ? slot - kPerRow : slot + kPerRow) - static_cast<int>(kGameSlots));
        return kNavMoved;
    }
    if (dir == kNavLeft || dir == kNavRight)
    {
        int right = dir == kNavRight;
        int edge = right ? (col + 1 == kPerRow || slot + 1 >= panelSlots(p)) : col == 0;
        playSound(0, kSoundMove);
        if (!edge)
        {
            focusExtra(p, p->focus + (right ? 1 : -1));
            return kNavMoved;
        }
        unfocusExtra(p);
        g_setFocus(panel, 0xFFFFFFFFu);
        return right ? kNavLeaveRight : kNavLeaveLeft;
    }
    return kNavPass;
}

/* Clicks on an extra slot and on the strip, the select button on the strip, and the controller's moves (rowNav). The
 * game takes the select button the same way: on the local player's card, the mouse's on what it is over and the
 * controller's on what has the focus. kNavMoved is its "handled, nothing to open". */
uint64_t navHook(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t navOn)
{
    Panel* p = findPanel(panel);
    if (p == nullptr || !p->built) return g_nav(panel, input, unused, navOn);
    if (panel[kPanelExpanded] && isPressed(input, kActionSelect))
    {
        int mouse = inputModes()[kModeMouse];
        if (mouse && p->hover >= 0)
        {
            playSound(0, kSoundSelect);
            focusExtra(p, p->hover);
            LOG_ONCE(kLogPick, "click on extra slot %d", p->focus + static_cast<int>(kGameSlots) + 1);
            return kNavOpenClick;
        }
        if (p->stripOk && p->pickRow < 0 && (mouse ? p->stripHover : p->stripFocus))
        {
            toggleFold(p);
            return kNavMoved;
        }
        if (mouse && p->ctlShown && ctlClick(p)) return kNavMoved;
    }
    if (navOn)
    {
        uint64_t moved = rowNav(p, navDir(input));
        if (moved != kNavPass) return moved;
    }
    /* On the select button with an extra slot focused, the game sees its slot 4 focused and opens the picker in
     * stratagem mode. openPickerHook below retargets it. */
    return g_nav(panel, input, unused, navOn);
}

double openPickerHook(uint8_t* screen, uint64_t unused)
{
    /* Read before the call because the open itself may touch the card's focus. */
    Panel* p = findPanel(localCard(screen) + kCardPanel);
    int focus = p != nullptr && p->built ? p->focus : -1;
    double result = g_openPicker(screen, unused);
    if (focus >= 0 && get32(screen + kScreenPickerMode) == kPickerStratagems)
    {
        put32(screen + kScreenPickerSlot, kGameSlots + static_cast<uint32_t>(focus));
        if (p->focus != focus) focusExtra(p, focus);
        LOG_ONCE(kLogPick, "picker opened on extra slot %d", focus + static_cast<int>(kGameSlots) + 1);
    }
    syncPickLayout(screen);
    return result;
}

uint8_t pickerInputHook(uint8_t* screen, uint64_t input)
{
    uint8_t* outer = g_pickingScreen;
    int outerPicked = g_picked;
    g_pickingScreen = screen;
    g_picked = 0;
    uint8_t result = g_pickerInput(screen, input);
    g_pickingScreen = outer;
    g_picked = outerPicked;
    syncPickLayout(screen); /* a pick may have moved the picker on to another row's slot */
    return result;
}

/* A pick into slot 5 and up goes into the extra widget, and the commit that follows puts it in the record. The game's
 * network message for one slot is not sent for these. The commit's caller sends the whole loadout. */
void setSlotHook(uint8_t* card, uint32_t slot, uint32_t stable)
{
    if (g_pickingScreen != nullptr) g_picked = 1;
    Panel* p = slot < kGameSlots ? nullptr : findPanel(card + kCardPanel);
    if (slot < kGameSlots || slot >= (p != nullptr && p->built ? panelSlots(p) : g_slots))
    {
        g_setSlot(card, slot, stable); /* the game's own, which ignores slot 4 and up */
        return;
    }
    if (p == nullptr || !p->built) return;
    /* The picker never sets a locked slot or stable id 0, but another mod calling the setter (a preset) might. A
     * locked slot stays empty, and 0 empties the slot, as the refresh does with type 0. */
    uint8_t* w = extraWidget(p, slot - kGameSlots);
    if (isLocked(w)) return;
    uint32_t type = stable != 0 ? stableToType(stable) : 0;
    widgetSetType(w, type);
    LOG_ONCE(kLogPick, "slot %u set to type %u (stable id %u)", slot + 1, type, stable);
}

/* After a pick the game moves on to an empty one of its four, or closes the picker when they are full. The picker then
 * moves to an empty extra slot. Not on the back button's close (no slot was set) or another view of the card. */
uint64_t closePickerHook(uint8_t* screen, uint64_t unused)
{
    uint8_t* card = localCard(screen);
    if (screen == g_pickingScreen && g_picked && get32(screen + kScreenPickerMode) == kPickerStratagems &&
        get32(card + kCardMode) == 0)
    {
        Panel* p = findPanel(card + kCardPanel);
        if (p != nullptr && p->built)
            for (uint32_t k = 0; k < p->extra; k++)
            {
                uint8_t* w = extraWidget(p, k);
                if (get32(w + kWidgetType) != 0 || isLocked(w)) continue;
                put32(screen + kScreenPickerSlot, kGameSlots + k);
                p->folded = 0; /* the picks from here on are in rows the fold hides, so unfold */
                focusExtra(p, static_cast<int>(k));
                LOG_ONCE(kLogPick, "picker moves on to extra slot %u", k + kGameSlots + 1);
                syncPickLayout(screen);
                return 0;
            }
    }
    uint64_t result = g_closePicker(screen, unused);
    syncPickLayout(screen);
    return result;
}

} // namespace mss
