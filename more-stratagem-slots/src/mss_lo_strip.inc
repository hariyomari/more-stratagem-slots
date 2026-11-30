/* ---- the fold strip ---------------------------------------------------------------------------------------------- */

/* A loadout of collapse_rows rows or more (2 by default: more than 8 slots) has a strip under its slots, unless
 * collapse is off. Folded, the card shows the game's four and the strip, with the number of slots it hides
 * ("SHOW [+12]"); a click on the strip, or the select button with the focus on it, shows the rows under the game's
 * four, above the strip ("HIDE [-12]"), and the same hides them again. So the card is only as tall as its rows while
 * the player wants to see them: the equipment row is anchored to the panel's top, and whatever another mod draws by
 * it goes up with every row (Dedicated Melee Slot's pick box left the screen with 16 slots and more).
 * The fold is one for every card, the other players' too (their strips show it and take no input), and every build of
 * the loadout screen starts folded: LoadoutCard_BuildPanel runs once for each card of each screen (two visits in one
 * session built the cards twice, at new addresses), and it is the only code that zeroes the panel's shown loadout.
 * A panel lays its slots out for the fold in the hooks that are given it (SyncFold), never from the table: an entry
 * outlives its panel.
 * The rows open and close over FOLD_SECONDS, unless collapse_animate is off: each panel has how far its rows are open
 * (fold_pos), and SyncFold moves it towards the fold by the time that has passed and lays the panel out for it, every
 * frame until it is there (the card's update calls the hover hook every frame). The game has tweens of its own for a
 * node's place, size and alpha, but a tween holds its node until it ends, and the extra slots are not the game's to
 * tear down.
 * Research: research/loadout-fold-findings.md. */
static void LabelText(uint8_t* node, const char* text);
static void SyncFold(Panel* p);
static int Locked(const uint8_t* widget);
static int LocalRecord(const uint8_t* loadout);
static uint8_t* g_commit_card; /* the local card to commit again at its next hover (see "the count's changes on the
                               * local card") */
static void UnfocusExtra(Panel* p);
static void CtlEditEnd(int keep);
static int GameFocused(void);
static void ToggleFold(Panel* p);

static int Folded(const Panel* p) { return p->strip_ok && p->folded; }

static float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/* How much of the rows under the game's four shows, 0 to 1: fold_pos eased at both ends (smoothstep, as the game
 * eases the card's own change of size). A panel without a strip in use shows them all. */
static float FoldOpen(const Panel* p)
{
    return p->strip_ok ? Smooth(p->fold_pos) : 1.0f;
}

/* How far the strip is in, 0 to 1, eased. */
static float StripIn(const Panel* p) { return p->strip_built ? Smooth(p->strip_pos) : 0.0f; }

/* The strip is in use with collapse_rows rows or more, and collapse on: on every card, each folding its own. */
static int StripWanted(const Panel* p) { return p->strip_built && g_fold_set && p->rows + 1 >= g_fold_rows; }

/* The control shows on the local player's card, outside the picker, and not while joined (the host's count is
 * everyone's: only the host or a player on their own changes it). */
static int CountHidden(void);       /* see "settings in force" */
static int CtlShown(const Panel* p)
{
    return p->ctl_ok && p->panel[PANEL_EXPANDED] && p->pick_row < 0 && !CountHidden();
}

/* The strip's text and colours. The frame's are a slot widget's own, plain, hovered and focused, and so is how thick
 * it is (SlotWidget_ApplyState, which lays the frame out again after it too); the text takes the same colours. */
static void StripDraw(Panel* p)
{
    if (!p->strip_ok) return;
    char text[24];
    wsprintfA(text, Folded(p) ? "SHOW [+%u]" : "HIDE [-%u]", p->extra);
    LabelText(p->strip + STRIP_TEXT, text);
    int look = p->strip_focus ? 2 : p->strip_hover ? 1 : 0;
    if (look == p->strip_look) return;
    p->strip_look = look;
    static const float kText[3][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    static const float kFill[3][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f } };
    static const float kFrame[3][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    node_set_color(p->strip + STRIP_TEXT, kText[look]);
    node_set_color(p->strip + STRIP_FILL, kFill[look]);
    if (g_frame_on)
    {
        uint8_t* frame = p->strip + STRIP_FRAME;
        float thick = look ? 3.0f : 2.0f;
        node_set_color(frame, kFrame[look]);
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        frame_layout(frame);
    }
}

/* Makes the strip and links it under the panel, after the extra widgets and on the same condition: its nodes must
 * have taken the UI context of the game's slots (the text's font comes from it). Without it the panel has no strip,
 * and shows every row. A panel gets one by the collapse settings at its build: collapse on, and collapse_rows rows or
 * more. */
static void BuildStrip(Panel* p, uint64_t want, const char* how)
{
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->strip_look = -1;
    if (!g_fold_on || !g_fold_set) return;
    uint8_t *box = p->strip, *fill = box + STRIP_FILL, *text = box + STRIP_TEXT, *frame = box + STRIP_FRAME;
    memset(box, 0, STRIP_BYTES);
    node_init(box, NODE_KIND_BOX);
    node_init(fill, NODE_KIND_FILL);
    Put32(fill + FILL_IMAGE, 0xFFFFFFFFu);
    text_init(text);
    if (g_frame_on) frame_init(frame, LAYER_CARD_FRAME);
    if (Get64(box + NODE_CONTEXT) != want || Get64(fill + NODE_CONTEXT) != want || Get64(text + NODE_CONTEXT) != want ||
        (g_frame_on && Get64(frame + NODE_CONTEXT) != want)) /* (the frame's images are made in the same call) */
    {
        LOG_ONCE(LOG_BUILD, "panel %p (%s): the fold strip got UI context %llx, the game's slots have %llx; no strip, "
                 "every row shows", (void*)p->panel, how, (unsigned long long)Get64(box + NODE_CONTEXT),
                 (unsigned long long)want);
        return;
    }
    node_set_size(box, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
    node_set_pivot(box, 0);
    node_set_anchor(box, 0);
    node_set_size(fill, Vec2(STRIP_FILL_WIDTH, STRIP_FILL_HEIGHT));
    node_set_position(fill, Vec2(SLOT_INSET, SLOT_INSET));
    node_set_alpha(fill, 1.0f);
    node_set_layer(fill, LAYER_CARD_FILL);
    node_add_child(box, fill, 0);
    if (g_frame_on)
    {
        /* its lines and its sides' gap before its size, then its layout, as SlotWidget_ApplyState does it */
        float thick = 2.0f, gap = STRIP_SIDE_GAP;
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        memcpy(frame + FRAME_SIDE_GAP, &gap, 4);
        node_set_size(frame, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
        node_set_alpha(frame, 1.0f);
        node_add_child(box, frame, 0);
        frame_layout(frame);
    }
    text_font(text, TEXT_STYLE_ROW, 1, 1, 1.0f, 0);
    node_set_pivot(text, Vec2(0.5f, 0.5f));
    node_set_anchor(text, Vec2(0.5f, 0.5f));
    node_set_alpha(text, 1.0f);
    node_set_layer(text, LAYER_CARD_TEXT);
    node_add_child(box, text, 0);
    node_add_child(p->panel, box, 0); /* placed by PlaceSlots */
    p->strip_built = 1;
    p->strip_ok = StripWanted(p);
    p->strip_pos = p->strip_ok ? 1.0f : 0.0f;
    p->strip_tick = 0;
    StripDraw(p);
    LOG_ONCE(LOG_FOLD, "panel %p (%s): fold strip linked, %s%s", (void*)p->panel, how,
             p->folded ? "folded" : "unfolded",
             p->strip_ok ? "" : " (not in use at this count)");
}

