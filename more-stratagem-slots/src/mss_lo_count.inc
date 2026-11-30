/* ---- the count control ------------------------------------------------------------------------------------------- */

/* A bar under the strip on the local player's card: "-", the count, "+". A click on - or +, the mouse wheel over the
 * bar, or a number typed after a click on the count changes the player's own slots, as the settings menu does (saved,
 * then in force), and every card follows at once (Recount). Off (grey) during a mission and at 4 or 20; not there
 * while joined. The mouse only (and the keyboard for typing). Made like the strip: boxes, filled rectangles, texts and
 * frames of the game's own, linked under the panel. */
static int CountLocked(void);       /* see "settings in force" */
static int SetCount(uint32_t slots);
static uint32_t OwnSlots(void);
static volatile LONG64 g_ctl_wheel_until; /* GetTickCount64: the mouse hook takes the wheel for the bar until then */
static volatile LONG g_ctl_wheel_steps;   /* + up, - down */
static volatile LONG g_ctl_editing; /* the count is being typed (the local card's): the keyboard hook takes every key */
static volatile LONG64 g_ctl_edit_seen; /* GetTickCount64 of the last update that saw it (the hook lets go 250 ms on) */
static char g_ctl_typed[4];         /* ... what was typed so far */
static volatile LONG g_ctl_clicked;  /* the mouse hook saw a left click (a click elsewhere ends the typing) */
static int g_keyboard_ok;            /* the keyboard hook is in (typing needs it) */
/* Keys the keyboard hook took while typing, for the game thread (a ring of 16, the hook's thread writes) */
static SRWLOCK g_typed_lock = SRWLOCK_INIT;
static uint32_t g_typed_keys[16], g_typed_head, g_typed_tail;

/* Each part's look: 0 plain, 1 hovered, 2 being typed into (yellow), 3 off (grey). As the strip's: the frame thicker
 * and white or yellow when hovered or typed into. */
static void CtlPartDraw(Panel* p, int part, int look)
{
    if (look == p->ctl_looks[part]) return;
    p->ctl_looks[part] = look;
    static const float kText[4][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                       { 0.35f, 0.35f, 0.35f } };
    static const float kFill[4][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f },
                                       { 0.141f, 0.141f, 0.141f } };
    static const float kFrame[4][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                        { 0.25f, 0.25f, 0.25f } };
    uint8_t* base = p->ctl + CTL_PART(part);
    node_set_color(base + CTL_PART_TEXT, kText[look]);
    node_set_color(base + CTL_PART_FILL, kFill[look]);
    if (g_frame_on)
    {
        uint8_t* frame = base + CTL_PART_FRAME;
        float thick = look == 1 || look == 2 ? 3.0f : 2.0f;
        node_set_color(frame, kFrame[look]);
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        frame_layout(frame);
    }
}

static void CtlDraw(Panel* p)
{
    if (!p->ctl_ok) return;
    char text[8];
    if (g_ctl_editing) wsprintfA(text, "%s_", g_ctl_typed);
    else wsprintfA(text, "%u", g_slots);
    LabelText(p->ctl + CTL_PART(CTL_COUNT_PART) + CTL_PART_TEXT, text); /* (only when it changed) */
    int locked = CountLocked();
    int minus_on = !locked && g_slots > GAME_SLOTS, plus_on = !locked && g_slots < MAX_SLOTS;
    CtlPartDraw(p, CTL_MINUS_PART, !minus_on ? 3 : p->ctl_hover == CTL_MINUS_PART ? 1 : 0);
    CtlPartDraw(p, CTL_PLUS_PART, !plus_on ? 3 : p->ctl_hover == CTL_PLUS_PART ? 1 : 0);
    CtlPartDraw(p, CTL_COUNT_PART, locked ? 3 : g_ctl_editing ? 2 : p->ctl_hover == CTL_COUNT_PART ? 1 : 0);
}

/* One part: a box at x in the bar, a filled rectangle 5 inside it, a text in its middle and a frame round it. */
static int CtlPart(uint8_t* bar, int part, float x, float width, uint64_t want)
{
    uint8_t *box = bar + CTL_PART(part), *fill = box + CTL_PART_FILL, *text = box + CTL_PART_TEXT,
            *frame = box + CTL_PART_FRAME;
    node_init(box, NODE_KIND_BOX);
    node_init(fill, NODE_KIND_FILL);
    Put32(fill + FILL_IMAGE, 0xFFFFFFFFu);
    text_init(text);
    if (g_frame_on) frame_init(frame, LAYER_CARD_FRAME);
    if (Get64(box + NODE_CONTEXT) != want || Get64(fill + NODE_CONTEXT) != want || Get64(text + NODE_CONTEXT) != want ||
        (g_frame_on && Get64(frame + NODE_CONTEXT) != want))
        return 0;
    node_set_size(box, Vec2(width, STRIP_HEIGHT));
    node_set_pivot(box, 0);
    node_set_anchor(box, 0);
    node_set_position(box, Vec2(x, 0.0f));
    node_set_size(fill, Vec2(width - 2.0f * SLOT_INSET, STRIP_FILL_HEIGHT));
    node_set_position(fill, Vec2(SLOT_INSET, SLOT_INSET));
    node_set_alpha(fill, 1.0f);
    node_set_layer(fill, LAYER_CARD_FILL);
    node_add_child(box, fill, 0);
    if (g_frame_on)
    {
        float thick = 2.0f, gap = STRIP_SIDE_GAP;
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        memcpy(frame + FRAME_SIDE_GAP, &gap, 4);
        node_set_size(frame, Vec2(width, STRIP_HEIGHT));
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
    node_add_child(bar, box, 0);
    return 1;
}

static void BuildCtl(Panel* p, uint64_t want, const char* how)
{
    p->ctl_ok = p->ctl_shown = 0;
    p->ctl_hover = -1;
    p->ctl_looks[0] = p->ctl_looks[1] = p->ctl_looks[2] = -1;
    if (!g_fold_on) return; /* (the strip's code: boxes, rectangles and text) */
    uint8_t* bar = p->ctl;
    memset(bar, 0, CTL_BYTES);
    node_init(bar, NODE_KIND_BOX);
    const float gap = SLOT_PITCH - 80.0f; /* 5, as between two slots */
    if (Get64(bar + NODE_CONTEXT) != want || !CtlPart(bar, CTL_MINUS_PART, 0.0f, CTL_BTN, want) ||
        !CtlPart(bar, CTL_COUNT_PART, CTL_BTN + gap, STRIP_WIDTH - 2.0f * (CTL_BTN + gap), want) ||
        !CtlPart(bar, CTL_PLUS_PART, STRIP_WIDTH - CTL_BTN, CTL_BTN, want))
    {
        LOG_ONCE(LOG_BUILD, "panel %p (%s): the count control got another UI context; none", (void*)p->panel, how);
        return;
    }
    node_set_size(bar, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
    node_set_pivot(bar, 0);
    node_set_anchor(bar, 0);
    node_add_child(p->panel, bar, 0); /* placed by PlaceSlots */
    LabelText(bar + CTL_PART(CTL_MINUS_PART) + CTL_PART_TEXT, "-"); /* (texts once linked, as the strip's) */
    LabelText(bar + CTL_PART(CTL_PLUS_PART) + CTL_PART_TEXT, "+");
    p->ctl_ok = 1;
    CtlDraw(p);
}

/* Typing the count: a click on it, then digits (top row or numpad) and Backspace; Enter or a click elsewhere puts the
 * number in, Esc drops it. While typing, the keyboard hook (on the wheel's thread) takes every key before the game sees
 * it (Windows keys and Alt+Tab aside), so nothing else of the game's reacts; it lets go by itself if the card stops
 * updating. */
static void CtlEditEnd(int keep)
{
    if (!g_ctl_editing) return;
    InterlockedExchange(&g_ctl_editing, 0);
    if (keep && g_ctl_typed[0] != 0)
    {
        uint32_t n = 0;
        for (const char* d = g_ctl_typed; *d; d++) n = n * 10 + (uint32_t)(*d - '0');
        n = n < GAME_SLOTS ? GAME_SLOTS : n > MAX_SLOTS ? MAX_SLOTS : n;
        SetCount(n);
        play_sound(0, SOUND_PICKED); /* a number put in: the stratagem picker's sound for a pick */
    }
    g_ctl_typed[0] = 0;
}

static void CtlEditKeys(void)
{
    for (;;)
    {
        uint32_t key = 0;
        AcquireSRWLockExclusive(&g_typed_lock);
        int any = g_typed_tail != g_typed_head;
        if (any) key = g_typed_keys[g_typed_tail++ % 16];
        ReleaseSRWLockExclusive(&g_typed_lock);
        if (!any) break;
        if (!g_ctl_editing) continue;
        int digit = key >= '0' && key <= '9' ? (int)(key - '0') : key >= VK_NUMPAD0 && key <= VK_NUMPAD9 ?
                    (int)(key - VK_NUMPAD0) : -1;
        size_t len = strlen(g_ctl_typed);
        if (digit >= 0 && len < 2)
        {
            g_ctl_typed[len] = (char)('0' + digit);
            g_ctl_typed[len + 1] = 0;
        }
        else if (key == VK_BACK && len > 0) g_ctl_typed[len - 1] = 0;
        else if (key == VK_RETURN) CtlEditEnd(1);
        else if (key == VK_ESCAPE) CtlEditEnd(0);
    }
}

/* Every frame, from the local card's hover: what the cursor is over, the wheel, the typing. */
static void CtlUpdate(Panel* p, uint8_t* cursor, uint8_t cursor_off)
{
    /* While a part waits for its layout (a frame drawn thicker or thinner makes its box wait a frame), the hover stays
     * as it was, as the strip's does: tested then, it would drop, draw the frame back, and flicker. */
    int waiting = (Get32(p->ctl + NODE_FLAGS) & NODE_UNPLACED) != 0;
    for (int part = 0; part < 3 && !waiting; part++)
        waiting = (Get32(p->ctl + CTL_PART(part) + NODE_FLAGS) & NODE_UNPLACED) != 0 ||
                  (g_frame_on && (Get32(p->ctl + CTL_PART(part) + CTL_PART_FRAME + NODE_FLAGS) & NODE_UNPLACED) != 0);
    int over = waiting ? p->ctl_hover : -1;
    if (!waiting && !cursor_off)
        for (int part = 0; part < 3 && over < 0; part++)
            if (cursor_over(cursor, p->ctl + CTL_PART(part), 0)) over = part;
    if (cursor_off) over = -1;
    if (over >= 0 && over != p->ctl_hover) play_sound(0, SOUND_MOVE); /* onto a part: a slot's hover sound */
    p->ctl_hover = over;
    int locked = CountLocked();
    if (locked) CtlEditEnd(0);
    ULONGLONG ms = GetTickCount64();
    InterlockedExchange64(&g_ctl_wheel_until, over >= 0 && !locked ? (LONG64)(ms + 250u) : 0);
    LONG steps = InterlockedExchange(&g_ctl_wheel_steps, 0);
    if (steps != 0 && !locked)
    {
        CtlEditEnd(0);
        int want = (int)OwnSlots() + steps;
        want = want < (int)GAME_SLOTS ? (int)GAME_SLOTS : want > (int)MAX_SLOTS ? (int)MAX_SLOTS : want;
        if (SetCount((uint32_t)want)) play_sound(0, SOUND_MOVE);
    }
    InterlockedExchange64(&g_ctl_edit_seen, (LONG64)ms);
    CtlEditKeys();
    /* a click anywhere but on the count puts the number in (one on the count is CtlClick's) */
    if (InterlockedExchange(&g_ctl_clicked, 0) && g_ctl_editing && over != CTL_COUNT_PART) CtlEditEnd(1);
    CtlDraw(p);
}

/* A click on the local card (Nav): on -, + or the count. 1 if the bar took it. Any click ends typing. */
static int CtlClick(Panel* p)
{
    int part = CtlShown(p) ? p->ctl_hover : -1;
    if (part != CTL_COUNT_PART) CtlEditEnd(1);
    if (part < 0 || CountLocked()) return part >= 0;
    if (part == CTL_COUNT_PART)
    {
        if (g_ctl_editing) CtlEditEnd(1);
        else if (g_keyboard_ok)
        {
            g_ctl_typed[0] = 0;
            AcquireSRWLockExclusive(&g_typed_lock);
            g_typed_tail = g_typed_head; /* nothing from before */
            ReleaseSRWLockExclusive(&g_typed_lock);
            InterlockedExchange64(&g_ctl_edit_seen, (LONG64)GetTickCount64());
            InterlockedExchange(&g_ctl_clicked, 0);
            InterlockedExchange(&g_ctl_editing, 1);
            play_sound(0, SOUND_SELECT);
        }
    }
    else if (SetCount(OwnSlots() + (part == CTL_PLUS_PART ? 1u : (uint32_t)-1)))
        play_sound(0, SOUND_PICKED); /* as a typed number put in */
    CtlDraw(p);
    return 1;
}

