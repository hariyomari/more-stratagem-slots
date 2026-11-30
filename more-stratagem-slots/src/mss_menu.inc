/* ---- the settings menu ------------------------------------------------------------------------------------------- */

/* A screen over the game (SDK 17: add_screen) with every setting and Apply, opened and closed with menu_key (Ctrl+Plus
 * by default). A screen's own key can't have Ctrl, Shift or Alt, so the screen has none and MenuKeyTick watches the
 * keys; a new one works at once. It opens anywhere; during a mission and its loading, Apply saves everything and the
 * slots, page lock and added stratagems wait for the mission's end (their rows say so, see ApplySettings). It is drawn
 * on HellForge's render thread and never calls the game: it edits a draft (m_*, the render thread's own), Apply hands
 * the draft to Tick (g_apply, under g_menu_lock), and Tick saves it, applies it and shows the result back (g_view). It
 * dims the game behind it but leaves it moving (no backdrop: that is a still of the frame the screen opened on). */
static int g_menu_id;                  /* add_screen's id; 0: no menu */
static volatile LONG g_menu_open;      /* between opened(1) and opened(0) */
static volatile LONG g_menu_capturing; /* a key row waits for a key: the menu's keys then don't close it */
static SRWLOCK g_menu_lock = SRWLOCK_INIT;
typedef struct
{
    Settings own;         /* the player's own, saved */
    int host_on, hosting, old_file;
    uint32_t host_slots;
    int host_lock;
    int apply_pending;
} MenuView;
static MenuView g_view;   /* Tick writes it */
static Settings g_apply;  /* the menu writes it */
static int g_apply_pending;

static Settings m_draft;  /* render thread */
static int m_capture = -1; /* the key row waiting for a key, or -1 */
static float m_saved;     /* seconds "SAVED" still shows */

/* Tick: g_view from the settings now. */
static void MenuPublish(void)
{
    if (g_menu_id == 0) return;
    AcquireSRWLockExclusive(&g_menu_lock);
    g_view.own = g_own;
    g_view.host_on = g_host_on;
    g_view.hosting = g_role == HF_SESSION_HOST;
    g_view.old_file = g_old_file;
    g_view.host_slots = g_host_slots;
    g_view.host_lock = g_host_lock;
    g_view.apply_pending = g_apply_pending;
    ReleaseSRWLockExclusive(&g_menu_lock);
}

/* Tick: the menu's Apply, if it was pressed. */
static int MenuTake(Settings* out)
{
    int taken = 0;
    AcquireSRWLockExclusive(&g_menu_lock);
    if (g_apply_pending)
    {
        *out = g_apply;
        g_apply_pending = 0;
        taken = 1;
    }
    ReleaseSRWLockExclusive(&g_menu_lock);
    return taken;
}

/* The key is down: Plus and Minus on the main keyboard or the numpad. */
static int KeyDown(uint32_t key)
{
    if ((GetAsyncKeyState((int)key) & 0x8000) != 0) return 1;
    if (key == VK_OEM_PLUS) return (GetAsyncKeyState(VK_ADD) & 0x8000) != 0;
    if (key == VK_OEM_MINUS) return (GetAsyncKeyState(VK_SUBTRACT) & 0x8000) != 0;
    return 0;
}

static uint32_t ModsDown(void)
{
    return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? KEYMOD_CTRL : 0) |
           ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? KEYMOD_SHIFT : 0) |
           ((GetAsyncKeyState(VK_MENU) & 0x8000) ? KEYMOD_ALT : 0);
}

/* Tick: the menu's keys (the key pressed with exactly its modifiers, the game in front) open or close it. */
static void MenuKeyTick(void)
{
    static int was;
    if (g_menu_id == 0) return;
    int down = GameFocused() && KeyDown(g_own.menu_key) && ModsDown() == g_own.menu_mods;
    if (down && !was && !g_menu_capturing) hf->screen_show(self, g_menu_id, g_menu_open ? 0 : 1);
    was = down;
}

enum { ROW_SLOTS, ROW_COLLAPSE, ROW_COLLAPSE_ROWS, ROW_COLLAPSE_ANIMATE, ROW_PREV, ROW_NEXT, ROW_WHEEL, ROW_INVERT,
       ROW_LOCK, ROW_ADDED, ROW_REARM, ROW_MENU_KEY, ROW_COUNT };
enum { KIND_STEP, KIND_TOGGLE, KIND_KEY };
/* Lower case throughout, as the menu shows it. */
static const struct { const char* label; const char* tip; int kind; } kRows[ROW_COUNT] = {
    { "stratagem slots", "slots in the loadout, clamped from 4 to 20. stratagems that don't fit in the stratagem list "
      "are split into pages.", KIND_STEP },
    { "collapse large loadouts", "a large loadout shows only its first row, with a bar under it that shows and hides "
      "the other rows.", KIND_TOGGLE },
    { "rows to collapse", "how many rows of four a loadout needs before it collapses.", KIND_STEP },
    { "animate the collapse", "the rows open and close over a moment. when off, they show and hide at once.",
      KIND_TOGGLE },
    { "previous page key", "the key that goes to the previous page while the stratagem list is open.",
      KIND_KEY },
    { "next page key", "the key that goes to the next page while the stratagem list is open.",
      KIND_KEY },
    { "mouse wheel", "use the mouse wheel to switch pages while the stratagem list is open.", KIND_TOGGLE },
    { "invert the mouse wheel", "wheel up goes to the previous page and wheel down to the next.", KIND_TOGGLE },
    { "page lock", "stops you from switching pages while a stratagem is in your hand or being called in.",
      KIND_TOGGLE },
    { "added stratagems in pages", "stratagems that other mods add during a mission go in pages after yours instead "
      "of on every page.", KIND_TOGGLE },
    { "eagle rearm on every page", "shows eagle rearm on every page once an eagle has spent a use.", KIND_TOGGLE },
    { "settings menu key", "the key that opens and closes this menu, with or without modifier keys.", KIND_KEY },
};

/* The rows that wait for the mission's end (ApplySettings), and those the host sets for everyone in co-op. */
static int RowWaits(int row) { return row == ROW_SLOTS || row == ROW_LOCK || row == ROW_ADDED; }
static int RowShared(int row) { return row == ROW_SLOTS || row == ROW_LOCK; }

static uint8_t* RowFlag(Settings* s, int row)
{
    switch (row)
    {
    case ROW_COLLAPSE: return &s->collapse;
    case ROW_COLLAPSE_ANIMATE: return &s->collapse_animate;
    case ROW_WHEEL: return &s->wheel;
    case ROW_INVERT: return &s->wheel_invert;
    case ROW_LOCK: return &s->page_lock;
    case ROW_ADDED: return &s->page_added;
    default: return &s->page_rearm;
    }
}

static void KeyName(uint32_t key, char* out, int size)
{
    if (key >= 'A' && key <= 'Z') { out[0] = (char)(key - 'A' + 'a'); out[1] = 0; return; }
    if (key >= '0' && key <= '9') { out[0] = (char)key; out[1] = 0; return; }
    if (key == VK_OEM_PLUS) { lstrcpynA(out, "plus", size); return; }
    if (key == VK_OEM_MINUS) { lstrcpynA(out, "minus", size); return; }
    LONG code = (LONG)(MapVirtualKeyA(key, MAPVK_VK_TO_VSC) << 16);
    if ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE || key == VK_DIVIDE ||
        key == VK_NUMLOCK || key == VK_RCONTROL || key == VK_RMENU)
        code |= 1 << 24; /* an extended key */
    if ((code >> 16) == 0 || GetKeyNameTextA(code, out, size) <= 0) wsprintfA(out, "key %u", key);
    CharLowerA(out);
}

/* The menu's keys as the menu shows them: "ctrl + plus". */
static void ComboName(uint32_t key, uint32_t mods, char* out, int size)
{
    char name[32];
    KeyName(key, name, sizeof name);
    wsprintfA(out, "%s%s%s%s", (mods & KEYMOD_CTRL) ? "ctrl + " : "", (mods & KEYMOD_SHIFT) ? "shift + " : "",
              (mods & KEYMOD_ALT) ? "alt + " : "", name);
    out[size - 1] = 0;
}

static int IsModifier(uint32_t key)
{
    return key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) ||
           key == VK_LWIN || key == VK_RWIN;
}

/* A row's default, as the hover card shows it. */
static void RowDefault(int row, char* out, int size)
{
    const Settings* s = &kDefaults;
    if (row == ROW_SLOTS) wsprintfA(out, "%u", s->slots);
    else if (row == ROW_COLLAPSE_ROWS) wsprintfA(out, "%u", s->collapse_rows);
    else if (row == ROW_PREV) KeyName(s->key_prev, out, size);
    else if (row == ROW_NEXT) KeyName(s->key_next, out, size);
    else if (row == ROW_MENU_KEY) ComboName(s->menu_key, s->menu_mods, out, size);
    else lstrcpynA(out, *RowFlag((Settings*)s, row) ? "on" : "off", size);
}

/* The look: greys, the game's fonts, lower case; light grey for what is chosen, gold for the host's. */
#define MENU_TEXT HF_RGBA(207, 207, 207, 255)
#define MENU_TITLE HF_RGBA(218, 218, 218, 255)
#define MENU_DIM HF_RGBA(134, 137, 142, 255)
#define MENU_FAINT HF_RGBA(116, 119, 124, 255)
#define MENU_LINE HF_RGBA(52, 55, 59, 255)
#define MENU_GOLD HF_RGBA(194, 168, 78, 255)
#define MENU_NOTE HF_RGBA(214, 150, 80, 255)

static int Over(const HfInput* in, float x0, float y0, float x1, float y1)
{
    return in->x >= x0 && in->x < x1 && in->y >= y0 && in->y < y1;
}

/* Every size in the menu, in the screen's units (1080 high, whatever the resolution), times this. */
#define MENU_SCALE 1.17f
#define K(n) ((n) * MENU_SCALE)
#define MENU_HOT_LINE HF_RGBA(150, 153, 158, 255)    /* an outline under the mouse */
#define MENU_FOCUS_LINE HF_RGBA(214, 214, 214, 255)  /* ... and a box waiting for a key */

/* A box of the menu: 1 when it is clicked. Looks: 0 a plain box, 1 chosen (light), 2 an outline (an unchosen
 * choice), 3 the host's chosen, 4 off, 5 a plain box with the focus (waiting for a key). */
static int m_box_hit; /* render thread: the mouse is over a box this frame */
static int MenuBox(const HfDraw* d, const HfInput* in, float x0, float y0, float x1, float y1, const char* text,
                   int look)
{
    int enabled = look != 3 && look != 4;
    if (Over(in, x0, y0, x1, y1)) m_box_hit = 1; /* (on or off: not a place to drag the menu from) */
    int over = enabled && Over(in, x0, y0, x1, y1);
    HfColour fill, line, ink;
    float thick = 1.0f;
    uint32_t face = HF_FACE_BODY;
    switch (look)
    {
    case 1: fill = line = HF_RGBA(212, 212, 212, 255); ink = HF_RGBA(17, 17, 17, 255); face = HF_FACE_TITLE; break;
    case 2: fill = 0; line = HF_RGBA(68, 71, 76, 255); ink = HF_RGBA(133, 136, 141, 255); break;
    case 3: fill = line = HF_RGBA(92, 94, 98, 255); ink = HF_RGBA(26, 26, 26, 255); face = HF_FACE_TITLE; break;
    case 4: fill = 0; line = HF_RGBA(51, 54, 58, 255); ink = HF_RGBA(90, 93, 98, 255); break;
    default: fill = HF_RGBA(42, 44, 48, 255); line = HF_RGBA(68, 71, 76, 255); ink = MENU_TEXT; break;
    }
    if (over && look != 1)
    {
        line = MENU_HOT_LINE;
        ink = HF_RGBA(235, 235, 235, 255);
    }
    if (look == 5)
    {
        line = MENU_FOCUS_LINE;
        thick = 2.0f;
    }
    d->rect(x0, y0, x1, y1, fill, line, thick);
    d->text((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, text, K(13.0f), face, HF_ALIGN_CENTRE, ink);
    return over && (in->pressed & HF_MOUSE_LEFT) != 0;
}

/* The co-op mark: a small solid crown, centred at x, y. */
static void SharedMark(const HfDraw* d, float x, float y, HfColour colour)
{
    static const HfPoint kCrown[7] = { { 1.5f, 8.6f }, { 1.5f, 2.6f }, { 4.6f, 5.4f }, { 7.0f, 1.2f }, { 9.4f, 5.4f },
                                       { 12.5f, 2.6f }, { 12.5f, 8.6f } };
    HfPoint points[7];
    for (int i = 0; i < 7; i++) points[i] = (HfPoint){ x + K(kCrown[i].x - 7.0f), y + K(kCrown[i].y - 5.0f) };
    d->polygon(points, 7, colour);
}

/* The row's setting differs between two settings (the draft and what is saved: the row is marked " *"). */
static int RowChanged(const Settings* a, const Settings* b, int row)
{
    switch (row)
    {
    case ROW_SLOTS: return a->slots != b->slots;
    case ROW_COLLAPSE_ROWS: return a->collapse_rows != b->collapse_rows;
    case ROW_PREV: return a->key_prev != b->key_prev;
    case ROW_NEXT: return a->key_next != b->key_next;
    case ROW_MENU_KEY: return a->menu_key != b->menu_key || a->menu_mods != b->menu_mods;
    default: return *RowFlag((Settings*)a, row) != *RowFlag((Settings*)b, row);
    }
}

/* Text wrapped at spaces to `width` (drawn when `draw`): the y after its last line. */
static float MenuWrap(const HfDraw* d, float x, float y, float width, const char* text, float size, uint32_t face,
                      HfColour colour, int draw)
{
    char line[256];
    const char* rest = text;
    while (*rest)
    {
        size_t fit = 0, n = 0;
        while (rest[n] && n < sizeof line - 1)
        {
            size_t word = n;
            while (rest[word] == ' ') word++;
            while (rest[word] && rest[word] != ' ') word++;
            if (word >= sizeof line) break;
            memcpy(line, rest, word);
            line[word] = 0;
            if (fit != 0 && d->text_width(line, size, face) > width) break;
            fit = n = word;
        }
        if (fit == 0) fit = strlen(rest) < sizeof line - 1 ? strlen(rest) : sizeof line - 1;
        memcpy(line, rest, fit);
        line[fit] = 0;
        if (draw) d->text(x, y + size * 0.6f, line, size, face, HF_ALIGN_LEFT, colour);
        y += size * 1.35f;
        rest += fit;
        while (*rest == ' ') rest++;
    }
    return y;
}

/* A card at the mouse: a first line in the heavier face (light: the regular one, in the descriptions' grey, as the
 * version's release date has it), then (body not NULL) more in the regular one, wrapped. Kept on the screen. */
static void HoverCard(const HfDraw* d, const HfInput* in, const char* first, const char* body, int light)
{
    const float size = K(13.0f), line = size * 1.35f, inset = K(10.0f);
    const uint32_t face = light ? HF_FACE_BODY : HF_FACE_TITLE;
    float width = K(250.0f), inner = width - 2.0f * inset;
    if (body == NULL) width = d->text_width(first, size, face) + 2.0f * inset;
    float height = K(8.0f) + line + (body != NULL ? K(3.0f) + MenuWrap(d, 0, 0, inner, body, size, HF_FACE_BODY, 0, 0) :
                                     0.0f) + K(6.0f);
    float x = in->x + K(16.0f), y = in->y + K(20.0f);
    if (x + width > d->width - 4.0f) x = in->x - K(16.0f) - width;
    if (y + height > d->height - 4.0f) y = in->y - K(8.0f) - height;
    d->rect(x, y, x + width, y + height, HF_RGBA(27, 29, 32, 250), HF_RGBA(58, 60, 64, 255), 1.0f);
    d->text(x + inset, y + K(8.0f) + size * 0.6f, first, size, face, HF_ALIGN_LEFT,
            light ? HF_RGBA(167, 170, 174, 255) : HF_RGBA(228, 228, 228, 255));
    if (body != NULL)
        MenuWrap(d, x + inset, y + K(8.0f) + line + K(3.0f), inner, body, size, HF_FACE_BODY,
                 HF_RGBA(167, 170, 174, 255), 1);
}

static char g_version[24];  /* the mod's version, its release date and its id, from its manifest (MenuVersion), ""
                             * unknown */
static char g_released[24];
static char g_id[64];
static float m_wheel;       /* render thread: a wheel's part of a notch over a number */
static float m_move_x, m_move_y;   /* render thread: how far the menu was dragged from the middle (kept until the game
                                    * closes) */
static int m_dragging;             /* ... being dragged by its title line */
static float m_grab_x, m_grab_y;   /* ... the mouse's place then, less the move */

/* A string field of a small JSON object (the manifest's), into out; "" when it has none. */
static void JsonText(const char* json, const char* key, char* out, size_t size)
{
    char quoted[40];
    out[0] = 0;
    snprintf(quoted, sizeof quoted, "\"%s\"", key);
    const char* v = strstr(json, quoted);
    if (v != NULL) v = strchr(v + strlen(quoted), ':');
    if (v != NULL) v = strchr(v, '"');
    if (v == NULL) return;
    v++;
    size_t n = 0;
    while (v[n] && v[n] != '"' && n < size - 1) n++;
    memcpy(out, v, n);
    out[n] = 0;
}

/* The version beside the title, its release date (the version's hover card) and the mod's id (the title's): "version",
 * "released" (yyyy-mm-dd) and "id" in the mod's hellforge-mod.json, read once at the start. HellForge reads the fields
 * it knows and leaves the others ("released" is this mod's own, as is "author", which nothing reads). */
static void MenuVersion(void)
{
    const char* folder = hf->mod_folder(self);
    if (folder == NULL) return;
    char path[1024];
    wchar_t wide[1024];
    static char text[4096];
    int missing = 0;
    snprintf(path, sizeof path, "%s\\hellforge-mod.json", folder);
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) || !ReadText(wide, text, sizeof text, &missing)) return;
    JsonText(text, "version", g_version, sizeof g_version);
    JsonText(text, "released", g_released, sizeof g_released);
    JsonText(text, "id", g_id, sizeof g_id);
}

/* What the crown means, for its hover card: as the player is now. */
static const char* SharedTitle(const MenuView* v)
{
    return v->host_on ? "using host configuration" : "shared in co-op";
}
static const char* SharedBody(const MenuView* v)
{
    return v->host_on ? "this setting uses the host's value while you're in their lobby." :
           v->hosting ? "this setting applies to everyone in your lobby." :
                        "when you host, this setting applies to everyone in your lobby.";
}

static int MenuDraw(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    (void)user;
    if (in->closing) return 0;
    MenuView v;
    AcquireSRWLockShared(&g_menu_lock);
    v = g_view;
    ReleaseSRWLockShared(&g_menu_lock);
    if (m_saved > 0.0f) m_saved -= dt;
    int in_game = g_in_game != 0;
    static const char kOldNote[] = "your settings file from before 0.4.0 is still in your hellforge mods folder "
                                   "(more-stratagem-slots.ini). its settings are copied over these each time the "
                                   "game starts, so anything you change here reverts when you restart. close the "
                                   "game and delete that file to keep your changes.";

    /* 575 units wide (460 times the scale), as tall as its rows, in the middle of the screen (1080 units high) */
    const float width = K(460.0f), pad = K(16.0f), row_h = K(26.0f), head_h = K(26.0f), ctl_w = K(92.0f);
    const float title_h = K(44.0f);
    float note_h = 0.0f;
    if (v.old_file) note_h = MenuWrap(d, 0, 0, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, 0, 0) + K(8.0f);
    const float height = title_h + 3.0f * head_h + ROW_COUNT * row_h + K(14.0f) + note_h + K(22.0f) + K(12.0f);
    /* dragged by its title line, and kept on the screen */
    if (m_dragging && !(in->down & HF_MOUSE_LEFT)) m_dragging = 0;
    if (m_dragging)
    {
        m_move_x = in->x - m_grab_x;
        m_move_y = in->y - m_grab_y;
    }
    float max_x = (d->width - width) * 0.5f, max_y = (d->height - height) * 0.5f;
    if (max_x < 0.0f) max_x = 0.0f;
    if (max_y < 0.0f) max_y = 0.0f;
    m_move_x = m_move_x < -max_x ? -max_x : m_move_x > max_x ? max_x : m_move_x;
    m_move_y = m_move_y < -max_y ? -max_y : m_move_y > max_y ? max_y : m_move_y;
    const float left = (d->width - width) * 0.5f + m_move_x, right = left + width;
    const float top = (d->height - height) * 0.5f + m_move_y;
    const float bottom = top + height, ctl_x = right - pad - ctl_w;
    m_box_hit = 0;
    int hit = 0; /* the mouse is over something of the menu's this frame (a box, a row, a card's place): no drag */
    d->rect(0.0f, 0.0f, d->width, d->height, HF_RGBA(0, 0, 0, 107), 0, 0.0f); /* the game goes on behind */
    d->rect(left, top, right, bottom, HF_RGBA(12, 13, 15, 240), HF_RGBA(44, 46, 50, 255), 1.0f);

    /* the title and the version, centred together; the version's hover card has its release date */
    const char* card_first = NULL; /* the hover card: first line, and its body (NULL: none) */
    const char* card_body = NULL;
    int card_light = 0; /* ... its first line in the regular face, dimmed (the version's release date) */
    char card_text[64];
    float title_w = d->text_width("more stratagem slots", K(18.0f), HF_FACE_TITLE);
    float version_w = g_version[0] ? d->text_width(g_version, K(13.0f), HF_FACE_BODY) : 0.0f;
    float gap = g_version[0] ? K(8.0f) : 0.0f;
    float tx = (left + right - title_w - gap - version_w) * 0.5f, ty = top + K(25.0f);
    d->text(tx, ty, "more stratagem slots", K(18.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, MENU_TITLE);
    if (g_id[0] && !m_dragging && Over(in, tx - K(2.0f), ty - K(11.0f), tx + title_w + K(2.0f), ty + K(11.0f)))
    {
        card_first = g_id; /* the title's hover card: the mod's id, as the version's has its date */
        card_light = 1;
    }
    if (g_version[0])
    {
        float vx = tx + title_w + gap;
        d->text(vx, ty + K(1.5f), g_version, K(13.0f), HF_FACE_BODY, HF_ALIGN_LEFT, MENU_FAINT);
        if (g_released[0] && !m_dragging &&
            Over(in, vx - K(2.0f), ty - K(9.0f), vx + version_w + K(2.0f), ty + K(9.0f)))
        {
            card_first = g_released;
            card_light = 1;
        }
    }

    /* a key for the row waiting for one: any key but Esc (it closes the menu), a mouse button or a modifier alone; the
     * menu key's row takes the modifiers held with it */
    if (m_capture >= 0)
        for (uint32_t i = 0; i < in->key_count && i < 16; i++)
        {
            uint32_t key = in->keys[i];
            if (key == VK_ESCAPE || key == 0 || key > 254 || key == VK_LBUTTON || key == VK_RBUTTON ||
                key == VK_MBUTTON || key == VK_XBUTTON1 || key == VK_XBUTTON2 || IsModifier(key))
                continue;
            if (key == VK_ADD) key = VK_OEM_PLUS;
            if (key == VK_SUBTRACT) key = VK_OEM_MINUS;
            if (m_capture == ROW_PREV) m_draft.key_prev = key;
            else if (m_capture == ROW_NEXT) m_draft.key_next = key;
            else
            {
                m_draft.menu_key = key;
                m_draft.menu_mods = ModsDown();
            }
            m_capture = -1;
            break;
        }
    int clicked = (in->pressed & HF_MOUSE_LEFT) != 0, used = 0;
    float y = top + title_h;
    for (int row = 0; row < ROW_COUNT; row++)
    {
        if (row == ROW_SLOTS || row == ROW_PREV || row == ROW_MENU_KEY) /* "- loadout ----------" */
        {
            const char* group = row == ROW_SLOTS ? "loadout" : row == ROW_PREV ? "paging" : "menu";
            float hy = y + head_h * 0.5f + K(2.0f), gx = left + pad + K(18.0f);
            d->rect(left + pad, hy, left + pad + K(10.0f), hy + K(1.0f), HF_RGBA(90, 93, 98, 255), 0, 0.0f);
            float gw = d->text(gx, hy, group, K(13.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, MENU_DIM);
            d->rect(gx + gw + K(8.0f), hy, right - pad, hy + K(1.0f), MENU_LINE, 0, 0.0f);
            y += head_h;
        }
        int host = v.host_on && RowShared(row); /* the host's while joined */
        float y0 = y, y1 = y + row_h, cy = y + row_h * 0.5f, by0 = cy - K(10.0f), by1 = cy + K(10.0f);
        int on_row = !m_dragging && Over(in, left, y0, right, y1);
        if (on_row) hit = 1; /* a row is never a place to drag from */
        float name_x1 = ctl_x - K(6.0f); /* the card: the row up to its control (a gap short of it) */
        int on_name = on_row && in->x < name_x1;
        if (on_name) d->rect(left + 1.0f, y0, name_x1, y1, HF_RGBA(29, 31, 35, 255), 0, 0.0f);
        char name[48];
        wsprintfA(name, RowChanged(&m_draft, &v.own, row) ? "%s *" : "%s", kRows[row].label); /* not applied yet */
        float label = d->text(left + K(26.0f), cy, name, K(15.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                              host ? HF_RGBA(143, 146, 150, 255) : MENU_TEXT);
        int on_crown = 0;
        if (RowShared(row))
        {
            float mx = left + K(26.0f) + label + K(14.0f);
            SharedMark(d, mx, cy, host ? MENU_GOLD : MENU_FAINT);
            on_crown = on_row && Over(in, mx - K(10.0f), cy - K(9.0f), mx + K(10.0f), cy + K(9.0f));
        }
        if (on_crown)
        {
            card_first = SharedTitle(&v);
            card_body = SharedBody(&v);
        }
        else if (on_name)
        {
            lstrcpyA(card_text, "default ");
            RowDefault(row, card_text + 8, (int)sizeof card_text - 8);
            card_first = card_text;
            card_body = kRows[row].tip;
        }
        if (in_game && RowWaits(row) && !host)
            d->text(ctl_x - K(8.0f), cy, "applied after the mission", K(11.0f), HF_FACE_BODY, HF_ALIGN_RIGHT,
                    MENU_FAINT);
        char text[48];
        if (kRows[row].kind == KIND_STEP)
        {
            uint32_t* value = row == ROW_SLOTS ? &m_draft.slots : &m_draft.collapse_rows;
            uint32_t lo = row == ROW_SLOTS ? GAME_SLOTS : 2, hi = row == ROW_SLOTS ? MAX_SLOTS : MAX_SLOTS / PER_ROW;
            uint32_t shown = host ? v.host_slots : *value;
            /* the mouse wheel over the row: up adds one, as on the loadout card's control */
            if (on_row && !host && in->wheel != 0.0f)
            {
                m_wheel += in->wheel;
                for (; m_wheel >= 1.0f; m_wheel -= 1.0f) if (*value < hi) (*value)++;
                for (; m_wheel <= -1.0f; m_wheel += 1.0f) if (*value > lo) (*value)--;
            }
            if (MenuBox(d, in, ctl_x, by0, ctl_x + K(22.0f), by1, "-", !host && *value > lo ? 0 : 4))
            {
                (*value)--;
                used = 1;
            }
            if (MenuBox(d, in, ctl_x + K(70.0f), by0, ctl_x + ctl_w, by1, "+", !host && *value < hi ? 0 : 4))
            {
                (*value)++;
                used = 1;
            }
            float nx0 = ctl_x + K(25.0f), nx1 = ctl_x + K(67.0f);
            int hot = !host && Over(in, nx0, by0, nx1, by1); /* the number's box: an outline like a button's */
            d->rect(nx0, by0, nx1, by1, HF_RGBA(22, 23, 26, 255), hot ? MENU_HOT_LINE : HF_RGBA(68, 71, 76, 255), 1.0f);
            wsprintfA(text, "%u", shown);
            d->text((nx0 + nx1) * 0.5f, cy, text, K(13.0f), HF_FACE_TITLE, HF_ALIGN_CENTRE,
                    host ? HF_RGBA(108, 111, 116, 255) : HF_RGBA(214, 214, 214, 255));
        }
        else if (kRows[row].kind == KIND_TOGGLE)
        {
            uint8_t* flag = RowFlag(&m_draft, row);
            int on = host ? v.host_lock : *flag;
            int chosen = host ? 3 : 1, other = host ? 4 : 2;
            if (MenuBox(d, in, ctl_x, by0, ctl_x + K(44.5f), by1, "off", on ? other : chosen) && on)
            {
                *flag = 0;
                used = 1;
            }
            if (MenuBox(d, in, ctl_x + K(47.5f), by0, ctl_x + ctl_w, by1, "on", on ? chosen : other) && !on)
            {
                *flag = 1;
                used = 1;
            }
        }
        else
        {
            if (m_capture == row && row == ROW_MENU_KEY)
            {
                /* the modifiers held so far, as they are pressed: "ctrl + ..." */
                uint32_t mods = ModsDown();
                if (mods == 0) lstrcpyA(text, "press a key");
                else
                    wsprintfA(text, "%s%s%s...", (mods & KEYMOD_CTRL) ? "ctrl + " : "",
                              (mods & KEYMOD_SHIFT) ? "shift + " : "", (mods & KEYMOD_ALT) ? "alt + " : "");
            }
            else if (m_capture == row) lstrcpyA(text, "press a key");
            else if (row == ROW_MENU_KEY) ComboName(m_draft.menu_key, m_draft.menu_mods, text, sizeof text);
            else KeyName(row == ROW_PREV ? m_draft.key_prev : m_draft.key_next, text, sizeof text);
            if (MenuBox(d, in, ctl_x, by0, ctl_x + ctl_w, by1, text, m_capture == row ? 5 : 0))
            {
                m_capture = m_capture == row ? -1 : row;
                used = 1;
            }
        }
        y += row_h;
    }
    if (clicked && !used) m_capture = -1; /* a click elsewhere: no key after all */
    InterlockedExchange(&g_menu_capturing, m_capture >= 0);

    /* the old file's note, then the legend (its card says what the crown means) and the buttons */
    y += K(14.0f);
    if (v.old_file)
        y = MenuWrap(d, left + pad, y, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, MENU_NOTE, 1) + K(8.0f);
    float fy0 = y, fy1 = y + K(22.0f), fcy = y + K(11.0f);
    SharedMark(d, left + pad + K(7.0f), fcy, v.host_on ? MENU_GOLD : MENU_FAINT);
    float legend_w = d->text(left + pad + K(18.0f), fcy, SharedTitle(&v), K(12.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                             v.host_on ? HF_RGBA(185, 164, 99, 255) : MENU_DIM);
    if (!m_dragging && Over(in, left + pad, fy0, left + pad + K(18.0f) + legend_w, fy1))
    {
        card_first = SharedTitle(&v);
        card_body = SharedBody(&v);
    }
    int changed = memcmp(&m_draft, &v.own, sizeof m_draft) != 0;
    float cx1 = right - pad, cx0 = cx1 - K(54.0f), ax1 = cx0 - K(6.0f), ax0 = ax1 - K(58.0f); /* close, apply */
    float dx1 = ax0 - K(6.0f), dx0 = dx1 - K(70.0f);                                          /* defaults */
    if (MenuBox(d, in, cx0, fy0, cx1, fy1, "close", 2)) hf->screen_show(self, g_menu_id, 0);
    if (MenuBox(d, in, ax0, fy0, ax1, fy1, m_saved > 0.0f ? "saved" : "apply",
                changed && !v.apply_pending ? 1 : 4))
    {
        AcquireSRWLockExclusive(&g_menu_lock);
        g_apply = m_draft;
        g_apply_pending = g_view.apply_pending = 1;
        ReleaseSRWLockExclusive(&g_menu_lock);
        m_saved = 2.0f;
    }
    if (MenuBox(d, in, dx0, fy0, dx1, fy1, "defaults", memcmp(&m_draft, &kDefaults, sizeof m_draft) != 0 ? 2 : 4))
        m_draft = kDefaults;

    /* a press on the menu where nothing takes it (the title line with the title and the version, the headers, the gaps,
     * the legend and the footer's middle) drags it: their hover cards take no click. Only the rows (crowns included)
     * and the boxes keep it. Known only now, with everything drawn */
    if (!m_dragging && (in->pressed & HF_MOUSE_LEFT) && Over(in, left, top, right, bottom) && !hit && !m_box_hit)
    {
        m_dragging = 1;
        m_grab_x = in->x - m_move_x;
        m_grab_y = in->y - m_move_y;
    }
    if (card_first != NULL) HoverCard(d, in, card_first, card_body, card_light); /* last: over everything */
    return 1;
}

static void MenuOpened(void* user, int open)
{
    (void)user;
    InterlockedExchange(&g_menu_open, open);
    if (!open)
    {
        InterlockedExchange(&g_menu_capturing, 0);
        return;
    }
    AcquireSRWLockShared(&g_menu_lock);
    m_draft = g_view.own;
    ReleaseSRWLockShared(&g_menu_lock);
    m_capture = -1;
    m_saved = 0.0f;
}

static void AddMenu(const HfApi* api, HfMod* mod)
{
    if (api->size < offsetof(HfApi, screen_show) + sizeof(void*))
    {
        api->log(mod, "no settings menu (HellForge without screens over the game): the settings file still works");
        return;
    }
    MenuVersion();
    /* no key of its own: MenuKeyTick opens and closes it (static: the docs say only its name is copied) */
    static const HfScreen screen = { sizeof(HfScreen), "More Stratagem Slots settings", 0, HF_SCREEN_MODAL, NULL,
                                     MenuDraw, MenuOpened, NULL };
    g_menu_id = api->add_screen(mod, &screen);
    char name[48];
    ComboName(g_own.menu_key, g_own.menu_mods, name, sizeof name);
    if (g_menu_id == 0) api->log(mod, "no settings menu (the screen was refused; modloader.log says why)");
    else api->log(mod, "settings menu: %s opens and closes it", name);
}

