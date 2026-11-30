/* ---- focus ------------------------------------------------------------------------------------------------------- */

static void setState(uint8_t* widget, uint16_t bit, int on)
{
    uint16_t state, now;
    memcpy(&state, widget + kWidgetState, 2);
    now = on ? (uint16_t)(state | bit) : (uint16_t)(state & ~bit);
    if (now == state) return;
    memcpy(widget + kWidgetState, &now, 2);
    applyState(widget);
}

static int isLocked(const uint8_t* widget)
{
    uint16_t state;
    memcpy(&state, widget + kWidgetState, 2);
    return (state & kStateLocked) != 0;
}

/* The game's focus goes to its slot 4, drawn unfocused, and extra slot k is drawn focused in its place. */
static void focusExtra(Panel* p, int k)
{
    if (p->focus >= 0) setState(extraWidget(p, (uint32_t)p->focus), kStateFocus, 0);
    g_setFocus(p->panel, kGameSlots - 1);
    setState(gameSlot(p->panel, kGameSlots - 1), kStateFocus, 0);
    p->focus = k;
    setState(extraWidget(p, (uint32_t)k), kStateFocus, 1);
    if (p->stripFocus)
    {
        p->stripFocus = 0;
        stripDraw(p);
    }
}

/* The same for the fold strip. navHook gives the select button to the strip while it has the focus. */
static void focusStrip(Panel* p)
{
    if (p->focus >= 0) setState(extraWidget(p, (uint32_t)p->focus), kStateFocus, 0);
    p->focus = -1;
    g_setFocus(p->panel, kGameSlots - 1);
    setState(gameSlot(p->panel, kGameSlots - 1), kStateFocus, 0);
    p->stripFocus = 1;
    stripDraw(p);
}

/* Clears the game's focus too, so its next SetFocus starts from none (its slot 4 is already drawn unfocused). */
static void unfocusExtra(Panel* p)
{
    if (p->focus < 0 && !p->stripFocus) return;
    if (p->focus >= 0) setState(extraWidget(p, (uint32_t)p->focus), kStateFocus, 0);
    p->focus = -1;
    if (p->stripFocus)
    {
        p->stripFocus = 0;
        stripDraw(p);
    }
    put32(p->panel + kPanelFocus, 0xFFFFFFFFu);
    put32(p->panel + kPanelPrevFocus, 0xFFFFFFFFu);
}

/* Moves *pos towards `to` by the time since its last step, so the whole way takes kFoldSeconds at any frame rate. The
 * first call only starts the clock. */
static void stepTo(float* pos, LONGLONG* tick, float to, int atOnce, LONGLONG now)
{
    static LONGLONG perSecond;
    if (perSecond == 0)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        perSecond = frequency.QuadPart;
    }
    if (*pos == to) { *tick = 0; return; }
    if (atOnce) *pos = to;
    else if (*tick != 0)
    {
        float step = (float)((double)(now - *tick) / (double)perSecond) / kFoldSeconds;
        if (to > *pos) *pos = *pos + step < to ? *pos + step : to;
        else *pos = *pos - step > to ? *pos - step : to;
    }
    *tick = *pos == to ? 0 : now;
}

/* Steps the panel's rows and the strip towards where the fold puts them (see "the fold strip"). They get there at once
 * with collapse_animate off and while the picker has the card, where the rows are not in their places anyway. A slot
 * that goes out of sight loses the focus. */
static void syncFold(Panel* p)
{
    if (!p->built) return;
    float foldTo = isFolded(p) ? 0.0f : 1.0f, stripTo = p->stripOk ? 1.0f : 0.0f;
    if (p->foldPos == foldTo && p->stripPos == stripTo)
    {
        p->foldTick = p->stripTick = 0;
        return;
    }
    if (foldTo == 0.0f && p->focus >= 0) unfocusExtra(p);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int atOnce = p->pickRow >= 0 || !g_foldAnimate;
    stepTo(&p->foldPos, &p->foldTick, foldTo, atOnce, now.QuadPart);
    stepTo(&p->stripPos, &p->stripTick, stripTo, atOnce, now.QuadPart);
    placeSlots(p, p->pickRow);
}

/* Checks each frame whether the strip is in use and the control shown. The card's local flag comes with its refresh,
 * after its build, and a host's arrival hides the control. The strip is in place at once the first time after a build
 * and slides after that. */
static void syncState(Panel* p)
{
    int strip = stripWanted(p), ctl = isCtlShown(p);
    if (strip != p->stripOk || ctl != p->ctlShown || !p->synced)
    {
        if (strip && !p->stripOk)
        {
            p->folded = 1; /* comes back into use folded */
            p->foldPos = 0.0f;
        }
        if (!strip && p->stripFocus) unfocusExtra(p);
        p->stripOk = strip;
        if (!p->synced) p->stripPos = strip ? 1.0f : 0.0f;
        if (!ctl && g_ctlEditing && p->panel[kPanelExpanded]) ctlEditEnd(0);
        placeSlots(p, p->pickRow);
    }
    p->synced = 1;
}

/* The slot count changed while the card is up. Slots taken away are emptied, and the local card's record is committed
 * again (commitAgain) to cut its picks. */
static void recount(Panel* p)
{
    uint32_t was = p->extra;
    p->extra = g_extra;
    p->rows = (panelSlots(p) - 1) / kPerRow;
    for (uint32_t k = p->extra; k < was; k++)
        if (get32(extraWidget(p, k) + kWidgetType) != 0) widgetSetType(extraWidget(p, k), 0);
    if (p->focus >= (int)p->extra) unfocusExtra(p);
    p->hover = -1;
    LOG_ONCE(kLogFold, "panel %p: %u -> %u extra slots on the open card", (void*)p->panel, was, p->extra);
    const uint8_t* loadout = (const uint8_t*)(uintptr_t)get64(p->panel + kPanelShown);
    uint8_t* card = p->panel - kCardPanel;
    if (p->extra < was && commitBroadcast != NULL && loadout != NULL && localRecord(loadout) &&
        get64(card + kCardRecord) == (uint64_t)(uintptr_t)loadout)
        g_commitCard = card;
    placeSlots(p, p->pickRow);
    syncState(p);
    syncFold(p);
}

static void toggleFold(Panel* p)
{
    p->folded = !p->folded;
    playSound(0, kSoundSelect);
    LOG_ONCE(kLogFold, "fold strip of panel %p: %s", (void*)p->panel, p->folded ? "folded" : "unfolded");
    syncFold(p);
}

static int isPressed(const uint8_t* input, uint64_t action)
{
    return input[32u * inputIndex(action) + kInputEntries] != 0;
}

static const uint8_t* inputModes(void) { return *(const uint8_t* const*)(game + kRvaGInputMode); }

