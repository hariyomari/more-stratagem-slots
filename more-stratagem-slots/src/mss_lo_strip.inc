/* ---- the fold strip ---------------------------------------------------------------------------------------------- */

/* A loadout of collapse_rows rows or more (2 by default, so more than 8 slots) has a strip under its slots unless
 * collapse is off. Folded, the card shows the game's four and the strip ("SHOW [+12]"). A click on the strip, or the
 * select button with the focus on it, shows the other rows above it ("HIDE [-12]"). So the card is only tall while
 * the player wants to see the rows. The equipment row is anchored to the panel's top, and whatever another mod draws
 * by it goes up with every row (Dedicated Melee Slot's pick box left the screen with 16 slots and more).
 * Every card has its own fold, the other players' too (their strips show it and take no input), and starts folded at
 * each build of the loadout screen. LoadoutCard_BuildPanel runs once for each card of each screen (two visits in one
 * session built the cards twice, at new addresses), and it is the only code that zeroes the panel's shown loadout.
 * A panel is laid out in the hooks that are given it (syncFold), never from the table, as an entry outlives it.
 * The rows open and close over kFoldSeconds unless collapse_animate is off. syncFold moves foldPos towards the fold
 * every frame until it is there (the card's update calls the hover hook every frame). The game has tweens of its own
 * for a node's place, size and alpha, but a tween holds its node until it ends, and the extra slots are not the
 * game's to tear down.
 * Research: research/loadout-fold-findings.md. */
static void labelText(uint8_t* node, const char* text);
static void syncFold(Panel* p);
static int isLocked(const uint8_t* widget);
static int localRecord(const uint8_t* loadout);
static uint8_t* g_commitCard; /* the local card to commit again at its next hover (see "the count's changes on the
                              * local card") */
static void unfocusExtra(Panel* p);
static void ctlEditEnd(int keep);
static int gameFocused(void);
static void toggleFold(Panel* p);

static int isFolded(const Panel* p) { return p->stripOk && p->folded; }

static float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/* How much of the rows under the game's four shows, 0 to 1. foldPos eased at both ends (smoothstep, as the game
 * eases the card's own change of size). */
static float foldOpen(const Panel* p)
{
    return p->stripOk ? smooth(p->foldPos) : 1.0f;
}

/* How far the strip is in, 0 to 1, eased. */
static float stripIn(const Panel* p) { return p->stripBuilt ? smooth(p->stripPos) : 0.0f; }

/* In use with collapse on and collapse_rows rows or more. */
static int stripWanted(const Panel* p) { return p->stripBuilt && g_foldSet && p->rows + 1 >= g_foldRows; }

/* On the local player's card, outside the picker. Not while joined, as the host's count is everyone's. */
static int countHidden(void); /* see "settings in force" */
static int isCtlShown(const Panel* p)
{
    return p->ctlOk && p->panel[kPanelExpanded] && p->pickRow < 0 && !countHidden();
}

/* The frame's colours are a slot widget's own, plain, hovered and focused, and so is how thick it is
 * (SlotWidget_ApplyState, which lays the frame out again after it too). The text takes the same colours. */
static void stripDraw(Panel* p)
{
    if (!p->stripOk) return;
    char text[24];
    wsprintfA(text, isFolded(p) ? "SHOW [+%u]" : "HIDE [-%u]", p->extra);
    labelText(p->strip + kStripText, text);
    int look = p->stripFocus ? 2 : p->stripHover ? 1 : 0;
    if (look == p->stripLook) return;
    p->stripLook = look;
    static const float kText[3][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    static const float kFill[3][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f } };
    static const float kFrame[3][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    nodeSetColor(p->strip + kStripText, kText[look]);
    nodeSetColor(p->strip + kStripFill, kFill[look]);
    if (g_frameOn)
    {
        uint8_t* frame = p->strip + kStripFrame;
        float thick = look ? 3.0f : 2.0f;
        nodeSetColor(frame, kFrame[look]);
        memcpy(frame + kFrameThickness, &thick, 4);
        frameLayout(frame);
    }
}

/* Its nodes must have taken the UI context of the game's slots (the text's font comes from it). Without it the panel
 * has no strip and shows every row. Whether a panel gets one is set by the collapse setting at its build. */
static void buildStrip(Panel* p, uint64_t want, const char* how)
{
    p->stripBuilt = p->stripOk = p->stripFocus = p->stripHover = 0;
    p->stripLook = -1;
    if (!g_foldOn || !g_foldSet) return;
    uint8_t *box = p->strip, *fill = box + kStripFill, *text = box + kStripText, *frame = box + kStripFrame;
    memset(box, 0, kStripBytes);
    nodeInit(box, kNodeKindBox);
    nodeInit(fill, kNodeKindFill);
    put32(fill + kFillImage, 0xFFFFFFFFu);
    textInit(text);
    if (g_frameOn) frameInit(frame, kLayerCardFrame);
    if (get64(box + kNodeContext) != want || get64(fill + kNodeContext) != want || get64(text + kNodeContext) != want ||
        (g_frameOn && get64(frame + kNodeContext) != want)) /* (the frame's images are made in the same call) */
    {
        LOG_ONCE(kLogBuild, "panel %p (%s): the fold strip got UI context %llx, the game's slots have %llx; no strip, "
                 "every row shows", (void*)p->panel, how, (unsigned long long)get64(box + kNodeContext),
                 (unsigned long long)want);
        return;
    }
    nodeSetSize(box, vec2(kStripWidth, kStripHeight));
    nodeSetPivot(box, 0);
    nodeSetAnchor(box, 0);
    nodeSetSize(fill, vec2(kStripFillWidth, kStripFillHeight));
    nodeSetPosition(fill, vec2(kSlotInset, kSlotInset));
    nodeSetAlpha(fill, 1.0f);
    nodeSetLayer(fill, kLayerCardFill);
    nodeAddChild(box, fill, 0);
    if (g_frameOn)
    {
        /* its lines and its sides' gap before its size, then its layout, as SlotWidget_ApplyState does it */
        float thick = 2.0f, gap = kStripSideGap;
        memcpy(frame + kFrameThickness, &thick, 4);
        memcpy(frame + kFrameSideGap, &gap, 4);
        nodeSetSize(frame, vec2(kStripWidth, kStripHeight));
        nodeSetAlpha(frame, 1.0f);
        nodeAddChild(box, frame, 0);
        frameLayout(frame);
    }
    textFont(text, kTextStyleRow, 1, 1, 1.0f, 0);
    nodeSetPivot(text, vec2(0.5f, 0.5f));
    nodeSetAnchor(text, vec2(0.5f, 0.5f));
    nodeSetAlpha(text, 1.0f);
    nodeSetLayer(text, kLayerCardText);
    nodeAddChild(box, text, 0);
    nodeAddChild(p->panel, box, 0); /* placed by placeSlots */
    p->stripBuilt = 1;
    p->stripOk = stripWanted(p);
    p->stripPos = p->stripOk ? 1.0f : 0.0f;
    p->stripTick = 0;
    stripDraw(p);
    LOG_ONCE(kLogFold, "panel %p (%s): fold strip linked, %s%s", (void*)p->panel, how,
             p->folded ? "folded" : "unfolded",
             p->stripOk ? "" : " (not in use at this count)");
}

