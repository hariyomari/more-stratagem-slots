/* ---- the extra widgets (continued) ------------------------------------------------------------------------------- */

/* Builds the extra widgets the way LoadoutCard_BuildPanel builds the game's four, and links them under the panel. A
 * node takes a UI context when it is initialised (node + 248); if the extras did not get the game's four's, they are
 * not linked (built lazily, at another time than the screen's build, they might not). */
static void BuildExtras(Panel* p, const char* how)
{
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->extra = g_extra; /* the count now; Recount follows it while the card is up */
    p->rows = (PanelSlots(p) - 1) / PER_ROW;
    uint64_t want = Get64(p->panel + PANEL_SLOTS + NODE_CONTEXT);
    for (uint32_t k = 0; k < MAX_EXTRA; k++)
    {
        uint8_t* w = Extra(p, k);
        widget_init(w, 0, 0);
        uint64_t got = Get64(w + NODE_CONTEXT);
        if (got != want)
        {
            LOG_ONCE(LOG_BUILD, "panel %p (%s): the extra slots got UI context %llx, the game's slots have %llx; not shown",
                     (void*)p->panel, how, (unsigned long long)got, (unsigned long long)want);
            p->failed = 1;
            return;
        }
    }
    for (uint32_t k = 0; k < MAX_EXTRA; k++)
    {
        uint8_t* w = Extra(p, k); /* placed by PlaceSlots */
        node_set_pivot(w, 0);
        node_set_anchor(w, 0);
        node_add_child(p->panel, w, 0);
    }
    p->built = 1;
    p->failed = 0;
    p->focus = p->hover = p->pick_row = -1;
    LOG_ONCE(LOG_BUILD, "panel %p (%s): %u extra slots linked, UI context %llx", (void*)p->panel, how, p->extra,
             (unsigned long long)want);
    p->folded = 1; /* a new loadout screen's cards start folded */
    p->click_was = 0;
    BuildStrip(p, want, how);
    BuildCtl(p, want, how);
    p->fold_pos = Folded(p) ? 0.0f : 1.0f; /* a new panel starts at its fold, without moving there */
    p->fold_tick = 0;
}

/* The panel taller by the rows it shows under the game's four, and by the strip (the card's frame follows the panel's
 * height when the card updates; the equipment row is anchored to the panel's top, so it moves up with it). The game
 * sets the height in BuildPanel and in every refresh that runs, so this follows both. */
static void FitPanel(Panel* p)
{
    uint8_t* panel = p->panel;
    float want = PANEL_HEIGHT + (panel[PANEL_EXPANDED] ? PANEL_HEIGHT_EXPANDED : 0.0f) +
                 FoldOpen(p) * (float)p->rows * SLOT_PITCH + StripIn(p) * STRIP_STEP + (p->ctl_shown ? CTL_STEP : 0.0f);
    float width, height;
    memcpy(&width, panel + NODE_SIZE_X, 4);
    memcpy(&height, panel + NODE_SIZE_Y, 4);
    if (height != want) node_set_size(panel, Vec2(width, want));
}

/* Where the slots go: the game's four (and the booster box) move up by the rows shown under them, and those rows take
 * their place and below; the UI's y grows upwards, from the panel's bottom. With a strip, it has the place at the
 * bottom and every row is STRIP_STEP higher; folded, the rows under the game's four go far to the right, out of sight.
 * On the way between the two (FoldOpen) the game's four are a part of the way up, and a row under them is at its
 * place once they have passed half of it, fading in until they have passed all of it: nothing cuts a row off, so it
 * cannot slide out from behind the strip. The fade is the alpha of the widget's box, which SlotWidget_ApplyState
 * sets too (1.0, or 0.5 for a locked slot) at each change of the slot's state; it is set here again at each step.
 * pick_row >= 0: the stratagem picker is open on a slot of that row. The card then shows one row, at the game's row's
 * usual place (the rest of the panel is behind the card's header): that row goes there, the others and the strip past
 * the card's right edge. */
#define HIDE_X 4000.0f
static void PlaceSlots(Panel* p, int pick_row)
{
    p->pick_row = pick_row;
    float open = FoldOpen(p) * (float)p->rows; /* rows under the game's four that have room, and a part of one */
    p->ctl_shown = CtlShown(p);
    float ctl = p->ctl_shown ? CTL_STEP : 0.0f, strip = StripIn(p);
    float base = SLOT_ORIGIN + ctl + strip * STRIP_STEP;
    for (uint32_t slot = 0; slot < PanelSlots(p); slot++)
    {
        int row = (int)(slot / PER_ROW);
        uint8_t* w = slot < GAME_SLOTS ? GameSlot(p->panel, slot) : Extra(p, slot - GAME_SLOTS);
        float x = SLOT_ORIGIN + (float)(slot % PER_ROW) * SLOT_PITCH;
        float y = base + (row == 0 ? open : (float)((int)p->rows - row)) * SLOT_PITCH;
        float fade = 1.0f;
        if (pick_row >= 0)
        {
            if (row == pick_row) y = SLOT_ORIGIN;
            else x += HIDE_X;
        }
        else if (row > 0)
        {
            fade = (open - (float)((int)p->rows - row)) * 2.0f - 1.0f;
            fade = fade < 0.0f ? 0.0f : fade > 1.0f ? 1.0f : fade;
            if (fade == 0.0f) x += HIDE_X;
        }
        node_set_position(w, Vec2(x, y));
        if (row > 0 && p->strip_built) node_set_alpha(w, fade * (Locked(w) ? 0.5f : 1.0f));
    }
    for (uint32_t k = p->extra; k < MAX_EXTRA; k++) /* past the count: out of sight */
        node_set_position(Extra(p, k), Vec2(SLOT_ORIGIN + HIDE_X, SLOT_ORIGIN));
    float booster_x = BOOSTER_X, booster_y = base + open * SLOT_PITCH;
    if (pick_row >= 0)
    {
        if (pick_row == 0) booster_y = SLOT_ORIGIN;
        else booster_x += HIDE_X;
    }
    node_set_position(p->panel + PANEL_BOOSTER, Vec2(booster_x, booster_y));
    if (p->strip_built) /* sliding down and fading as it goes out of use, the other way as it comes in */
    {
        int gone = pick_row >= 0 || strip == 0.0f;
        node_set_position(p->strip, Vec2(SLOT_ORIGIN + (gone ? HIDE_X : 0.0f),
                                         SLOT_ORIGIN + ctl - (1.0f - strip) * STRIP_DROP));
        node_set_alpha(p->strip, strip);
    }
    if (p->ctl_ok) node_set_position(p->ctl, Vec2(SLOT_ORIGIN + (p->ctl_shown ? 0.0f : HIDE_X), SLOT_ORIGIN));
    FitPanel(p);
    StripDraw(p); /* its text says which way the fold goes */
    CtlDraw(p);
}

/* The screen's local card. Its place is read from the game's code at each use: a mod that makes room for more cards
 * moves them and rewrites the code that addresses them, after this mod has started (Complex Operations' build for
 * eight players puts them at screen + 0x2789A8). */
static uint8_t* LocalCard(uint8_t* screen)
{
    int32_t offset;
    memcpy(&offset, (const void*)(game + RVA_SCREEN_CARDS + LEA_DISPLACEMENT), 4);
    return screen + offset;
}

/* The layout for the loadout screen's picker state: one row while it picks a stratagem (the target's) or a booster (the
 * game's four, with the booster box), all of them otherwise. */
static void SyncPickLayout(uint8_t* screen)
{
    uint8_t* card = LocalCard(screen);
    Panel* p = FindPanel(card + CARD_PANEL);
    if (p == NULL || !p->built) return;
    int want = -1;
    uint32_t mode = Get32(screen + SCREEN_PICKER_MODE);
    if (mode == PICKER_STRATAGEMS && Get32(card + CARD_MODE) == 0)
    {
        uint32_t target = Get32(screen + SCREEN_PICKER_SLOT);
        if (target < PanelSlots(p)) want = (int)(target / PER_ROW);
    }
    else if (mode == PICKER_BOOSTERS && Get32(card + CARD_MODE) == 0) want = 0;
    if (want != p->pick_row) PlaceSlots(p, want);
    SyncFold(p); /* the picker's move on to an extra slot unfolds (ClosePicker) */
}

/* A panel's extra slots, built at its first sight since its build, with the count it had then (build_extra, which
 * BuildPanel sets). None for a card built at 4: it stays the game's until its next build, whatever the count does in
 * between. A panel with no entry was built before the hooks: with the rest of the hooks, the count now (the first
 * screen comes after them anyway); after late hooks none, as its screen may be up already. */
static Panel* ReadyPanel(uint8_t* panel, const char* how)
{
    Panel* p = FindPanel(panel);
    if (p == NULL)
    {
        if (g_late_hooks)
        {
            if (g_late_hooks)
                LOG_ONCE(LOG_BUILD, "panel %p (%s): built before the loadout hooks went in; its extra slots come at its "
                         "next build", (void*)panel, how);
            return NULL;
        }
        p = AddPanel(panel);
        if (p != NULL) p->build_extra = g_extra;
    }
    if (p == NULL) return NULL;
    if (!p->built && !p->failed)
    {
        BuildExtras(p, how);
        if (p->built) PlaceSlots(p, -1);
    }
    return p->built ? p : NULL;
}

/* A type's info row from the table the game uses, or NULL. The lea names the table: the game's own, of INFO_VANILLA
 * types, unless a mod adds stratagems. Then HellForge has moved it (and patched the lea) to one with room for
 * INFO_MOVED types (0.4) or more (0.5: 1,024 more than the game's), and RVA_G_STRATAGEM_ROWS holds how many it has.
 * 0.5 keeps that number there; on 0.4 the game sets it back to 149 when it loads its stratagem settings again. */
static const uint8_t* Info(uint32_t type)
{
    const uint8_t* lea = (const uint8_t*)(game + RVA_COOLDOWN_TABLE);
    int32_t disp;
    memcpy(&disp, lea + 3, 4);
    const uint8_t* const* table = (const uint8_t* const*)(lea + 7 + disp);
    uint32_t types = INFO_VANILLA;
    if ((uintptr_t)table != game + RVA_STRATAGEM_INFO)
    {
        types = Get32((const uint8_t*)(game + RVA_G_STRATAGEM_ROWS));
        if (types < INFO_MOVED) types = INFO_MOVED;
    }
    return type != 0 && type < types ? table[type] : NULL;
}

/* Would the refresh show this type? (its own filter: a known type with the flag, not 77 or 90 in the special mode) */
static int Shown(uint32_t type)
{
    const uint8_t* info = Info(type);
    if (info == NULL || (info[INFO_FLAGS] & 2) == 0) return 0;
    if ((type == 77 || type == 90) && special_mode()) return 0;
    return 1;
}

/* The record's shown entries after the first four, the way the refresh counts them: each one's index into the record,
 * at most `limit`. */
static uint32_t ExtraEntries(const uint8_t* loadout, uint32_t* index, uint32_t* count_out, uint32_t limit)
{
    uint32_t count = Get32(loadout + LOADOUT_COUNT), shown = 0, found = 0;
    if (count > LOADOUT_MAX) count = LOADOUT_MAX;
    for (uint32_t j = 0; j < count && found < limit; j++)
    {
        if (!Shown(Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT))) continue;
        if (shown++ < GAME_SLOTS) continue; /* one of the game's four */
        index[found++] = j;
    }
    if (count_out != NULL) *count_out = count;
    return found;
}

