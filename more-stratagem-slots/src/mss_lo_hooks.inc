/* ---- hooks ------------------------------------------------------------------------------------------------------- */

static int g_in_broadcast;     /* inside that commit */

static uint32_t BuildPanel(uint8_t* panel)
{
    uint32_t result = g_build_panel(panel);
    Panel* p = FindPanel(panel);
    if (p == NULL) p = AddPanel(panel); /* (at 4 too: its entry says it was built at 4) */
    if (p != NULL) p->built = p->failed = p->strip_ok = 0; /* the build reset the panel's children: link the extras again */
    if (p != NULL) /* nothing of the old screen's has the focus (BuildExtras sets these too, but not for a card at 4) */
    {
        p->focus = p->hover = p->pick_row = -1;
        p->strip_focus = p->strip_hover = 0;
    }
    if (p != NULL) p->remote_seen = 0xFFFFFFFFu;           /* and another player's card fills again */
    if (p != NULL) p->build_extra = g_extra;              /* the count this card keeps until its next build */
    g_commit_card = NULL; /* one asked for on the screen before waits for this screen's refresh */
    ReadyPanel(panel, "panel build");
    return result;
}

/* ---- the count's changes on the local card ----------------------------------------------------------------------- */

/* The loadout record keeps what was committed into it. When the count went down, the local card's record may hold more
 * picks after the first four than the card has slots: they would go to the mission without the player ever seeing
 * them. The local card is then committed again, as the game does after a pick (LobbyCard_CommitAndBroadcast: the
 * card's slots into its record, and the loadout to the other players), at the card's next hover, and the picks past
 * the count are gone (a slot taken away is emptied; it comes back empty). The profile keeps its own copy until the
 * player's next pick saves it, and the next loadout screen cuts that again. */

static int LocalRecord(const uint8_t* loadout)
{
    uint64_t peer = RecordPeer(loadout), local = LocalPeer();
    return peer != 0 && peer == local;
}

/* After a refresh that ran. A card the hooks did not see built is left as it is. */
static void CheckCount(uint8_t* panel, const uint8_t* loadout)
{
    if (commit_broadcast == NULL || loadout == NULL || g_in_broadcast) return;
    Panel* p = FindPanel(panel);
    if (p == NULL || (!p->built && p->build_extra != 0)) return; /* not seen built, or its extras failed: as it is */
    uint8_t* card = panel - CARD_PANEL;
    if (Get64(card + CARD_RECORD) != (uint64_t)(uintptr_t)loadout) return; /* not the record the commit writes */
    if (RecordPeer(loadout) == 0)
    {
        LOG_ONCE(LOG_TRIM, "panel %p: its record %p names no player; a lower count is not cut down here", (void*)panel,
                 (const void*)loadout);
        return;
    }
    if (!LocalRecord(loadout)) return; /* another player's card */
    uint32_t limit = p->built ? p->extra : 0, index[MAX_EXTRA];
    uint32_t found = ExtraEntries(loadout, index, NULL, MAX_EXTRA);
    if (found <= limit) return;
    LOG_ONCE(LOG_TRIM, "panel %p: its record %p holds %u picks after the first four, the card has %u slots for them: "
             "committed again", (void*)panel, (const void*)loadout, found, limit);
    g_commit_card = card;
}

/* The card's commit again, at its hover (inside the card's update, as the picker's own commit is). */
static void CommitAgain(uint8_t* panel)
{
    uint8_t* card = panel - CARD_PANEL;
    if (g_commit_card != card) return;
    g_commit_card = NULL;
    g_in_broadcast = 1;
    commit_broadcast(card, -1);
    g_in_broadcast = 0;
    LOG_ONCE(LOG_TRIM, "panel %p: committed again for the count (%u slots)", (void*)panel, g_slots);
}

static void Refresh(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force)
{
    /* The refresh returns early when nothing changed; then the extras are up to date too, once they exist. */
    Panel* known = FindPanel(panel);
    int runs = force || known == NULL || !known->built || Get64(panel + PANEL_SHOWN) != (uint64_t)(uintptr_t)loadout ||
               panel[PANEL_EXPANDED] != expanded;
    /* Shown for the first time, the game puts the focus on its first slot itself (without SetFocus). */
    if (known != NULL && known->built && Get64(panel + PANEL_SHOWN) == 0 && (known->focus >= 0 || known->strip_focus))
    {
        if (known->focus >= 0) SetState(Extra(known, (uint32_t)known->focus), STATE_FOCUS, 0);
        known->focus = -1;
        known->strip_focus = 0;
        StripDraw(known);
    }
    g_refresh(panel, loadout, expanded, force);
    if (!runs)
    {
        SyncFold(known); /* folded or unfolded on another card, or by the picker */
        return;
    }
    Panel* p = ReadyPanel(panel, "first refresh");
    if (p != NULL)
    {
        SyncFold(p);
        FitPanel(p); /* the refresh set the game's height again */
        FillExtras(p, loadout);
    }
    CheckCount(panel, loadout);
}

/* Appends entries for the given types, each with the uses the game's commit gives it (base + ship upgrades), up to
 * `slots` entries in all. */
static uint32_t AppendTypes(uint8_t* loadout, uint32_t count, const uint32_t* types, uint32_t n, uint32_t slots)
{
    for (uint32_t first = 0; first < n && count < slots; first += GAME_SLOTS)
    {
        int any = 0;
        for (uint32_t i = 0; i < GAME_SLOTS; i++)
        {
            uint32_t type = first + i < n ? types[first + i] : 0;
            Put32(g_fake_panel + COMMIT_TYPES + i * WIDGET_SIZE, type);
            any |= type != 0;
        }
        if (!any) continue;
        memcpy(g_scratch, loadout, LOADOUT_SIZE);
        g_commit(g_fake_panel, g_scratch);
        uint32_t made = Get32(g_scratch + LOADOUT_COUNT);
        for (uint32_t i = 0; i < made && i < GAME_SLOTS && count < slots; i++, count++)
            memcpy(loadout + LOADOUT_SLOTS + count * LOADOUT_SLOT, g_scratch + LOADOUT_SLOTS + i * LOADOUT_SLOT,
                   LOADOUT_SLOT);
    }
    return count;
}

static void* Commit(uint8_t* panel, uint8_t* loadout)
{
    /* The game's commit wipes the record's entries. Keep the extra ones first, in case this panel has no extra slots
     * to take them from (they would be lost from the profile at the next save otherwise). */
    uint32_t index[MAX_EXTRA], saved = 0, before = 0;
    if (loadout != NULL)
    {
        saved = ExtraEntries(loadout, index, &before, MAX_EXTRA);
        for (uint32_t k = 0; k < saved; k++)
            memcpy(g_saved + k * LOADOUT_SLOT, loadout + LOADOUT_SLOTS + index[k] * LOADOUT_SLOT, LOADOUT_SLOT);
    }

    void* result = g_commit(panel, loadout);
    if (loadout == NULL) return result;
    uint32_t count = Get32(loadout + LOADOUT_COUNT), game_count = count;
    if (count > LOADOUT_MAX) return result;

    Panel* p = FindPanel(panel);
    const char* from;
    uint32_t limit; /* the picks after the first four the record keeps */
    if (p != NULL && p->built)
    {
        uint32_t types[MAX_EXTRA];
        for (uint32_t k = 0; k < p->extra; k++) types[k] = Get32(Extra(p, k) + WIDGET_TYPE);
        count = AppendTypes(loadout, count, types, p->extra, PanelSlots(p));
        limit = p->extra;
        from = "the extra slots";
    }
    else
    {
        /* as many as the card's count at its build allows (none at 4: the card is the game's), or the count now for a
         * card the hooks did not see built */
        uint32_t allowed = p != NULL ? p->build_extra : g_extra;
        limit = 0;
        for (uint32_t k = 0; k < saved && k < allowed && count < GAME_SLOTS + allowed; k++, count++, limit++)
            memcpy(loadout + LOADOUT_SLOTS + count * LOADOUT_SLOT, g_saved + k * LOADOUT_SLOT, LOADOUT_SLOT);
        from = "the record (no extra slots on this panel)";
    }
    /* The lobby broadcast commits into a copy of its own first and packs that copy into lists of 16 without a check:
     * the copy gets the first 16 (the card's own record, its second commit, keeps them all). */
    const NT_TIB* tib = (const NT_TIB*)NtCurrentTeb();
    int on_stack = (uintptr_t)loadout >= (uintptr_t)tib->StackLimit && (uintptr_t)loadout < (uintptr_t)tib->StackBase;
    if (count > GAME_LIST_MAX && (on_stack || (uintptr_t)__builtin_return_address(0) == game + RVA_BROADCAST_RETURN))
    {
        memset(loadout + LOADOUT_SLOTS + GAME_LIST_MAX * LOADOUT_SLOT, 0, (size_t)(count - GAME_LIST_MAX) * LOADOUT_SLOT);
        LOG_ONCE(LOG_GUARD, "lobby broadcast: its copy %p gets the first 16 of %u", (void*)loadout, count);
        count = GAME_LIST_MAX;
    }
    Put32(loadout + LOADOUT_COUNT, count);
    if (count > game_count)
    {
        char list[MAX_EXTRA * 24] = "";
        for (uint32_t j = game_count; j < count; j++)
        {
            char one[24];
            wsprintfA(one, " %u:%u", Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT),
                      Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT + 4));
            lstrcatA(list, one);
        }
        LOG_ONCE(LOG_COMMIT, "commit panel %p into %p: %u before, the game wrote %u, %u after, from %s; type:uses%s",
                 (void*)panel, (void*)loadout, before, game_count, count, from, list);
    }
    return result;
}

/* Any focus change the game makes takes the focus off the extra slot or the strip. */
static uint64_t HookSetFocus(uint8_t* panel, uint32_t index)
{
    Panel* p = FindPanel(panel);
    if (p != NULL) UnfocusExtra(p);
    return g_set_focus(panel, index);
}

/* The mouse: after the game's own test of its widgets, the same test of the extra slots. With the virtual cursor the
 * game only draws hover (no index); so do the extra slots. The strip is tested the way the game tests the booster box
 * (a box of its own too), on the local player's card only. While the strip waits for its layout it keeps the hover
 * it had: drawing it hovered changes its frame, and with it the strip would lose the hover that changed it. */
static uint64_t Hover(uint8_t* panel, uint64_t unused, uint8_t cursor_off)
{
    uint64_t result = g_hover(panel, unused, cursor_off);
    if (g_commit_card != NULL) CommitAgain(panel);
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built) return result;
    if (p->extra != g_extra) Recount(p);
    SyncState(p);
    RemoteCards(p);
    int mouse_path = !(InputModes()[MODE_VIRTUAL_CURSOR] || cursor_off);
    uint8_t* cursor = *(uint8_t**)(game + RVA_G_CURSOR) + CURSOR;
    p->hover = -1;
    for (uint32_t k = 0; k < p->extra; k++)
    {
        uint8_t* w = Extra(p, k);
        if (mouse_path)
        {
            if (is_hovered(w)) p->hover = (int)k;
        }
        else
            SetState(w, STATE_HOVER, !cursor_off && cursor_over(cursor, w, 0));
    }
    if (p->strip_ok)
    {
        /* another player's card takes no input of the game's: its strip is tested with the mouse whenever it is in use,
         * and its click read here (a press of the left button while over it) */
        int local = panel[PANEL_EXPANDED] != 0;
        int can = local ? !cursor_off : InputModes()[MODE_MOUSE] && !InputModes()[MODE_VIRTUAL_CURSOR];
        int over = can && p->pick_row < 0 &&
                   ((Get32(p->strip + NODE_FLAGS) & NODE_UNPLACED) != 0 ? p->strip_hover :
                    cursor_over(cursor, p->strip, 0));
        if (over != p->strip_hover)
        {
            if (over) play_sound(0, SOUND_MOVE); /* the sound a slot plays as the mouse comes onto it (0x18936D0) */
            p->strip_hover = over;
            StripDraw(p);
        }
        if (!local)
        {
            int down = GameFocused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && !p->click_was && over) ToggleFold(p);
            p->click_was = down;
        }
    }
    if (p->ctl_shown) CtlUpdate(p, cursor, cursor_off);
    SyncFold(p); /* after the tests: they set a slot's state, and with it its alpha */
    return result;
}

/* Rows: down from the game's four into the rows under them and back up, the same column; left and right along a row
 * of extra slots (off the card at its ends, as from the game's row). The strip is under the last slot of every column
 * that is shown: down to it, up from it into the column the focus came down, and off the card to its left and right.
 * NAV_PASS: the game's own handling. */
#define NAV_PASS 0xFFu
static uint64_t RowNav(Panel* p, int32_t dir)
{
    uint8_t* panel = p->panel;
    int folded = Folded(p);
    if (p->strip_focus)
    {
        if (dir == NAV_DOWN) return 0; /* nothing under it */
        if (dir == NAV_TO_EQUIPMENT)
        {
            uint32_t col = p->strip_column;
            play_sound(0, SOUND_MOVE);
            uint32_t last = PanelSlots(p) - 1;
            if (!folded) /* the column's last slot that can take the focus */
                for (uint32_t slot = last - (last - col) % PER_ROW; slot >= GAME_SLOTS; slot -= PER_ROW)
                    if (!Locked(Extra(p, slot - GAME_SLOTS)))
                    {
                        FocusExtra(p, (int)(slot - GAME_SLOTS));
                        return NAV_MOVED;
                    }
            UnfocusExtra(p);
            g_set_focus(panel, col);
            return NAV_MOVED;
        }
        if (dir == NAV_LEFT || dir == NAV_RIGHT)
        {
            play_sound(0, SOUND_MOVE);
            UnfocusExtra(p);
            g_set_focus(panel, 0xFFFFFFFFu);
            return dir == NAV_RIGHT ? NAV_LEAVE_RIGHT : NAV_LEAVE_LEFT;
        }
        return NAV_PASS;
    }
    if (p->focus < 0)
    {
        uint32_t focus = Get32(panel + PANEL_FOCUS);
        if (dir != NAV_DOWN || focus >= GAME_SLOTS) return NAV_PASS;
        uint32_t k = focus + PER_ROW - GAME_SLOTS; /* the slot under it */
        if (!folded && k < p->extra && !Locked(Extra(p, k)))
        {
            play_sound(0, SOUND_MOVE);
            FocusExtra(p, (int)k);
            return NAV_MOVED;
        }
        if (!p->strip_ok) return NAV_PASS;
        play_sound(0, SOUND_MOVE);
        p->strip_column = focus;
        FocusStrip(p);
        return NAV_MOVED;
    }
    uint32_t slot = GAME_SLOTS + (uint32_t)p->focus, col = slot % PER_ROW;
    if (dir == NAV_DOWN || dir == NAV_TO_EQUIPMENT)
    {
        int up = dir == NAV_TO_EQUIPMENT;
        if (!up && slot + PER_ROW >= PanelSlots(p)) /* the column's last slot */
        {
            if (!p->strip_ok) return 0;
            play_sound(0, SOUND_MOVE);
            p->strip_column = col;
            FocusStrip(p);
            return NAV_MOVED;
        }
        play_sound(0, SOUND_MOVE);
        if (up && slot < 2 * PER_ROW) /* the row under the game's four: up into them */
        {
            UnfocusExtra(p);
            g_set_focus(panel, col);
        }
        else
            FocusExtra(p, (int)(up ? slot - PER_ROW : slot + PER_ROW) - (int)GAME_SLOTS);
        return NAV_MOVED;
    }
    if (dir == NAV_LEFT || dir == NAV_RIGHT)
    {
        int right = dir == NAV_RIGHT;
        int edge = right ? (col + 1 == PER_ROW || slot + 1 >= PanelSlots(p)) : col == 0;
        play_sound(0, SOUND_MOVE);
        if (!edge)
        {
            FocusExtra(p, p->focus + (right ? 1 : -1));
            return NAV_MOVED;
        }
        UnfocusExtra(p);
        g_set_focus(panel, 0xFFFFFFFFu);
        return right ? NAV_LEAVE_RIGHT : NAV_LEAVE_LEFT;
    }
    return NAV_PASS;
}

/* Clicks on an extra slot and on the strip, the select button on the strip, and the controller's way into and along
 * them (RowNav). The game takes the select button the same way: on the local player's card, the mouse's on what it
 * is over and the controller's on what has the focus. NAV_MOVED is its "handled, nothing to open". */
static uint64_t Nav(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t nav_on)
{
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built) return g_nav(panel, input, unused, nav_on);
    if (panel[PANEL_EXPANDED] && Pressed(input, ACTION_SELECT))
    {
        int mouse = InputModes()[MODE_MOUSE];
        if (mouse && p->hover >= 0)
        {
            play_sound(0, SOUND_SELECT);
            FocusExtra(p, p->hover);
            LOG_ONCE(LOG_PICK, "click on extra slot %d", p->focus + (int)GAME_SLOTS + 1);
            return NAV_OPEN_CLICK;
        }
        if (p->strip_ok && p->pick_row < 0 && (mouse ? p->strip_hover : p->strip_focus))
        {
            ToggleFold(p);
            return NAV_MOVED;
        }
        if (mouse && p->ctl_shown && CtlClick(p)) return NAV_MOVED;
    }
    if (nav_on)
    {
        uint64_t moved = RowNav(p, nav_dir(input));
        if (moved != NAV_PASS) return moved;
    }
    /* The rest (the select button with an extra slot focused: the game sees its slot 4 focused, opens the picker in
     * stratagem mode, and OpenPicker below retargets it). */
    return g_nav(panel, input, unused, nav_on);
}

static double OpenPicker(uint8_t* screen, uint64_t unused)
{
    /* The focused extra slot from before the call: the open itself may touch the card's focus. */
    Panel* p = FindPanel(LocalCard(screen) + CARD_PANEL);
    int focus = p != NULL && p->built ? p->focus : -1;
    double result = g_open_picker(screen, unused);
    if (focus >= 0 && Get32(screen + SCREEN_PICKER_MODE) == PICKER_STRATAGEMS)
    {
        Put32(screen + SCREEN_PICKER_SLOT, GAME_SLOTS + (uint32_t)focus);
        if (p->focus != focus) FocusExtra(p, focus);
        LOG_ONCE(LOG_PICK, "picker opened on extra slot %d", focus + (int)GAME_SLOTS + 1);
    }
    SyncPickLayout(screen);
    return result;
}

static uint8_t PickerInput(uint8_t* screen, uint64_t input)
{
    uint8_t* outer = g_picking_screen;
    int outer_picked = g_picked;
    g_picking_screen = screen;
    g_picked = 0;
    uint8_t result = g_picker_input(screen, input);
    g_picking_screen = outer;
    g_picked = outer_picked;
    SyncPickLayout(screen); /* a pick may have moved the picker on to another row's slot */
    return result;
}

/* A pick into slot 5+: into the extra widget (the commit that follows puts it in the record). The game's network
 * message for one slot is not sent for these; the commit's caller sends the whole loadout. */
static void SetSlot(uint8_t* card, uint32_t slot, uint32_t stable)
{
    if (g_picking_screen != NULL) g_picked = 1;
    Panel* p = slot < GAME_SLOTS ? NULL : FindPanel(card + CARD_PANEL);
    if (slot < GAME_SLOTS || slot >= (p != NULL && p->built ? PanelSlots(p) : g_slots))
    {
        g_set_slot(card, slot, stable); /* the game's own, which ignores slot 4 and up */
        return;
    }
    if (p == NULL || !p->built) return;
    /* The picker never sets a locked slot, nor stable id 0; another mod calling the setter (a preset) might: a locked
     * slot stays empty, and 0 empties the slot, as the refresh does with type 0. */
    uint8_t* w = Extra(p, slot - GAME_SLOTS);
    if (Locked(w)) return;
    uint32_t type = stable != 0 ? stable_to_type(stable) : 0;
    widget_set_type(w, type);
    LOG_ONCE(LOG_PICK, "slot %u set to type %u (stable id %u)", slot + 1, type, stable);
}

/* After a pick the game moves on to an empty one of its four, or closes the picker when they are full: then move on
 * to an empty extra slot instead. Not the back button's close (no slot was set), nor another view of the card. */
static uint64_t ClosePicker(uint8_t* screen, uint64_t unused)
{
    uint8_t* card = LocalCard(screen);
    if (screen == g_picking_screen && g_picked && Get32(screen + SCREEN_PICKER_MODE) == PICKER_STRATAGEMS &&
        Get32(card + CARD_MODE) == 0)
    {
        Panel* p = FindPanel(card + CARD_PANEL);
        if (p != NULL && p->built)
            for (uint32_t k = 0; k < p->extra; k++)
            {
                uint8_t* w = Extra(p, k);
                if (Get32(w + WIDGET_TYPE) != 0 || Locked(w)) continue;
                Put32(screen + SCREEN_PICKER_SLOT, GAME_SLOTS + k);
                p->folded = 0; /* the picks from here on are in the rows the fold hides: show them */
                FocusExtra(p, (int)k);
                LOG_ONCE(LOG_PICK, "picker moves on to extra slot %u", k + GAME_SLOTS + 1);
                SyncPickLayout(screen);
                return 0;
            }
    }
    uint64_t result = g_close_picker(screen, unused);
    SyncPickLayout(screen);
    return result;
}

