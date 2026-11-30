/* ---- focus ------------------------------------------------------------------------------------------------------- */

static void SetState(uint8_t* widget, uint16_t bit, int on)
{
    uint16_t state, now;
    memcpy(&state, widget + WIDGET_STATE, 2);
    now = on ? (uint16_t)(state | bit) : (uint16_t)(state & ~bit);
    if (now == state) return;
    memcpy(widget + WIDGET_STATE, &now, 2);
    apply_state(widget);
}

static int Locked(const uint8_t* widget)
{
    uint16_t state;
    memcpy(&state, widget + WIDGET_STATE, 2);
    return (state & STATE_LOCKED) != 0;
}

/* The game's focus goes to its slot 4, drawn unfocused, and extra slot k is drawn focused in its place. */
static void FocusExtra(Panel* p, int k)
{
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    g_set_focus(p->panel, GAME_SLOTS - 1);
    SetState(GameSlot(p->panel, GAME_SLOTS - 1), STATE_FOCUS, 0);
    p->focus = k;
    SetState(Extra(p, (uint32_t)k), STATE_FOCUS, 1);
    if (p->strip_focus)
    {
        p->strip_focus = 0;
        StripDraw(p);
    }
}

/* The same for the fold strip. Nav gives the select button to the strip while it has the focus. */
static void FocusStrip(Panel* p)
{
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    p->focus = -1;
    g_set_focus(p->panel, GAME_SLOTS - 1);
    SetState(GameSlot(p->panel, GAME_SLOTS - 1), STATE_FOCUS, 0);
    p->strip_focus = 1;
    StripDraw(p);
}

/* Clears the game's focus too, so its next SetFocus starts from none (its slot 4 is already drawn unfocused). */
static void UnfocusExtra(Panel* p)
{
    if (p->focus < 0 && !p->strip_focus) return;
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    p->focus = -1;
    if (p->strip_focus)
    {
        p->strip_focus = 0;
        StripDraw(p);
    }
    Put32(p->panel + PANEL_FOCUS, 0xFFFFFFFFu);
    Put32(p->panel + PANEL_PREV_FOCUS, 0xFFFFFFFFu);
}

/* Moves *pos towards `to` by the time since its last step, so the whole way takes FOLD_SECONDS at any frame rate. The
 * first call only starts the clock. */
static void StepTo(float* pos, LONGLONG* tick, float to, int at_once, LONGLONG now)
{
    static LONGLONG per_second;
    if (per_second == 0)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        per_second = frequency.QuadPart;
    }
    if (*pos == to) { *tick = 0; return; }
    if (at_once) *pos = to;
    else if (*tick != 0)
    {
        float step = (float)((double)(now - *tick) / (double)per_second) / FOLD_SECONDS;
        if (to > *pos) *pos = *pos + step < to ? *pos + step : to;
        else *pos = *pos - step > to ? *pos - step : to;
    }
    *tick = *pos == to ? 0 : now;
}

/* Steps the panel's rows and the strip towards where the fold puts them (see "the fold strip"). They get there at once
 * with collapse_animate off and while the picker has the card, where the rows are not in their places anyway. A slot
 * that goes out of sight loses the focus. */
static void SyncFold(Panel* p)
{
    if (!p->built) return;
    float fold_to = Folded(p) ? 0.0f : 1.0f, strip_to = p->strip_ok ? 1.0f : 0.0f;
    if (p->fold_pos == fold_to && p->strip_pos == strip_to)
    {
        p->fold_tick = p->strip_tick = 0;
        return;
    }
    if (fold_to == 0.0f && p->focus >= 0) UnfocusExtra(p);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int at_once = p->pick_row >= 0 || !g_fold_animate;
    StepTo(&p->fold_pos, &p->fold_tick, fold_to, at_once, now.QuadPart);
    StepTo(&p->strip_pos, &p->strip_tick, strip_to, at_once, now.QuadPart);
    PlaceSlots(p, p->pick_row);
}

/* Checks each frame whether the strip is in use and the control shown. The card's local flag comes with its refresh,
 * after its build, and a host's arrival hides the control. The strip is in place at once the first time after a build
 * and slides after that. */
static void SyncState(Panel* p)
{
    int strip = StripWanted(p), ctl = CtlShown(p);
    if (strip != p->strip_ok || ctl != p->ctl_shown || !p->synced)
    {
        if (strip && !p->strip_ok)
        {
            p->folded = 1; /* comes back into use folded */
            p->fold_pos = 0.0f;
        }
        if (!strip && p->strip_focus) UnfocusExtra(p);
        p->strip_ok = strip;
        if (!p->synced) p->strip_pos = strip ? 1.0f : 0.0f;
        if (!ctl && g_ctl_editing && p->panel[PANEL_EXPANDED]) CtlEditEnd(0);
        PlaceSlots(p, p->pick_row);
    }
    p->synced = 1;
}

/* The slot count changed while the card is up. Slots taken away are emptied, and the local card's record is committed
 * again (CommitAgain) to cut its picks. */
static void Recount(Panel* p)
{
    uint32_t was = p->extra;
    p->extra = g_extra;
    p->rows = (PanelSlots(p) - 1) / PER_ROW;
    for (uint32_t k = p->extra; k < was; k++)
        if (Get32(Extra(p, k) + WIDGET_TYPE) != 0) widget_set_type(Extra(p, k), 0);
    if (p->focus >= (int)p->extra) UnfocusExtra(p);
    p->hover = -1;
    LOG_ONCE(LOG_FOLD, "panel %p: %u -> %u extra slots on the open card", (void*)p->panel, was, p->extra);
    const uint8_t* loadout = (const uint8_t*)(uintptr_t)Get64(p->panel + PANEL_SHOWN);
    uint8_t* card = p->panel - CARD_PANEL;
    if (p->extra < was && commit_broadcast != NULL && loadout != NULL && LocalRecord(loadout) &&
        Get64(card + CARD_RECORD) == (uint64_t)(uintptr_t)loadout)
        g_commit_card = card;
    PlaceSlots(p, p->pick_row);
    SyncState(p);
    SyncFold(p);
}

static void ToggleFold(Panel* p)
{
    p->folded = !p->folded;
    play_sound(0, SOUND_SELECT);
    LOG_ONCE(LOG_FOLD, "fold strip of panel %p: %s", (void*)p->panel, p->folded ? "folded" : "unfolded");
    SyncFold(p);
}

static int Pressed(const uint8_t* input, uint64_t action)
{
    return input[32u * input_index(action) + INPUT_ENTRIES] != 0;
}

static const uint8_t* InputModes(void) { return *(const uint8_t* const*)(game + RVA_G_INPUT_MODE); }

