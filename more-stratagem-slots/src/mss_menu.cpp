/* ---- the settings menu ------------------------------------------------------------------------------------------- */
#include "mss_menu.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_mi_label.hpp"
#include "mss_settings.hpp"
#include "mss_host.hpp"
#include "mss_apply.hpp"

namespace mss
{

/* A screen over the game (add_screen, SDK 17) with every setting and Apply. A screen's own key can't have Ctrl, Shift
 * or Alt, so the screen has none and menuKeyTick watches menu_key. It is drawn on HellForge's render thread and never
 * calls the game. It edits a draft (m_*), Apply hands the draft to gameTick (g_apply, under g_menuLock), and gameTick saves
 * it, applies it and shows the result back (g_view). It has no backdrop, which would be a still of the frame the
 * screen opened on, so the game keeps moving behind the dim. */
static int g_menuId;                  /* add_screen's id, 0 when there is no menu */
static volatile LONG g_menuOpen;      /* between opened(1) and opened(0) */
static volatile LONG g_menuCapturing; /* a key row waits for a key, so the menu's keys don't close it */
static SRWLOCK g_menuLock = SRWLOCK_INIT;
struct MenuView
{
    Settings own; /* the player's own, saved */
    int hostOn, hosting, oldFile;
    uint32_t hostSlots;
    int hostLock;
    int applyPending;
};
static MenuView g_view;  /* gameTick writes it */
static Settings g_apply; /* the menu writes it */
static int g_applyPending;

static Settings m_draft; /* render thread */
static int m_capture = -1; /* the key row waiting for a key, or -1 */
static float m_saved; /* seconds "SAVED" still shows */

/* gameTick calls this to refresh g_view. */
void menuPublish()
{
    if (g_menuId == 0) return;
    AcquireSRWLockExclusive(&g_menuLock);
    g_view.own = g_own;
    g_view.hostOn = g_hostOn;
    g_view.hosting = g_role == HF_SESSION_HOST;
    g_view.oldFile = g_oldFile;
    g_view.hostSlots = g_hostSlots;
    g_view.hostLock = g_hostLock;
    g_view.applyPending = g_applyPending;
    ReleaseSRWLockExclusive(&g_menuLock);
}

/* gameTick calls this. 1 when Apply was pressed, with the draft in *out. */
int menuTake(Settings* out)
{
    int taken = 0;
    AcquireSRWLockExclusive(&g_menuLock);
    if (g_applyPending)
    {
        *out = g_apply;
        g_applyPending = 0;
        taken = 1;
    }
    ReleaseSRWLockExclusive(&g_menuLock);
    return taken;
}

/* Plus and Minus count on the main keyboard and on the numpad. */
static int keyDown(uint32_t key)
{
    if ((GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0) return 1;
    if (key == VK_OEM_PLUS) return (GetAsyncKeyState(VK_ADD) & 0x8000) != 0;
    if (key == VK_OEM_MINUS) return (GetAsyncKeyState(VK_SUBTRACT) & 0x8000) != 0;
    return 0;
}

static uint32_t modsDown()
{
    return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? kKeymodCtrl : 0) |
           ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? kKeymodShift : 0) |
           ((GetAsyncKeyState(VK_MENU) & 0x8000) ? kKeymodAlt : 0);
}

/* gameTick calls this. The menu key opens or closes the menu when exactly its modifiers are held. */
void menuKeyTick()
{
    static int was;
    if (g_menuId == 0) return;
    int down = gameFocused() && keyDown(g_own.menuKey) && modsDown() == g_own.menuMods;
    if (down && !was && !g_menuCapturing) hf->screen_show(self, g_menuId, g_menuOpen ? 0 : 1);
    was = down;
}

enum { kRowSlots, kRowCollapse, kRowCollapseRows, kRowCollapseAnimate, kRowPrev, kRowNext, kRowWheel, kRowInvert,
       kRowLock, kRowAdded, kRowRearm, kRowMenuKey, kRowCount };
enum { kKindStep, kKindToggle, kKindKey };
/* Lower case throughout, as the menu shows it. */
static const struct { const char* label; const char* tip; int kind; } kRows[kRowCount] = {
    { "stratagem slots", "slots in the loadout, clamped from 4 to 20. stratagems that don't fit in the stratagem list "
      "are split into pages.", kKindStep },
    { "collapse large loadouts", "a large loadout shows only its first row, with a bar under it that shows and hides "
      "the other rows.", kKindToggle },
    { "rows to collapse", "how many rows of four a loadout needs before it collapses.", kKindStep },
    { "animate the collapse", "the rows open and close over a moment. when off, they show and hide at once.",
      kKindToggle },
    { "previous page key", "the key that goes to the previous page while the stratagem list is open.",
      kKindKey },
    { "next page key", "the key that goes to the next page while the stratagem list is open.",
      kKindKey },
    { "mouse wheel", "use the mouse wheel to switch pages while the stratagem list is open.", kKindToggle },
    { "invert the mouse wheel", "wheel up goes to the previous page and wheel down to the next.", kKindToggle },
    { "page lock", "stops you from switching pages while a stratagem is in your hand or being called in.",
      kKindToggle },
    { "added stratagems in pages", "stratagems that other mods add during a mission go in pages after yours instead "
      "of on every page.", kKindToggle },
    { "eagle rearm on every page", "shows eagle rearm on every page once an eagle has spent a use.", kKindToggle },
    { "settings menu key", "the key that opens and closes this menu, with or without modifier keys.", kKindKey },
};

/* The rows that wait for the mission's end (applySettings), and those the host sets for everyone in co-op. */
static int rowWaits(int row) { return row == kRowSlots || row == kRowLock || row == kRowAdded; }
static int rowShared(int row) { return row == kRowSlots || row == kRowLock; }

static uint8_t* rowFlag(Settings* s, int row)
{
    switch (row)
    {
    case kRowCollapse: return &s->collapse;
    case kRowCollapseAnimate: return &s->collapseAnimate;
    case kRowWheel: return &s->wheel;
    case kRowInvert: return &s->wheelInvert;
    case kRowLock: return &s->page_lock;
    case kRowAdded: return &s->page_added;
    default: return &s->pageRearm;
    }
}

static void keyName(uint32_t key, char* out, int size)
{
    if (key >= 'A' && key <= 'Z') { out[0] = static_cast<char>(key - 'A' + 'a'); out[1] = 0; return; }
    if (key >= '0' && key <= '9') { out[0] = static_cast<char>(key); out[1] = 0; return; }
    if (key == VK_OEM_PLUS) { lstrcpynA(out, "plus", size); return; }
    if (key == VK_OEM_MINUS) { lstrcpynA(out, "minus", size); return; }
    LONG code = static_cast<LONG>(MapVirtualKeyA(key, MAPVK_VK_TO_VSC) << 16);
    if ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE || key == VK_DIVIDE ||
        key == VK_NUMLOCK || key == VK_RCONTROL || key == VK_RMENU)
        code |= 1 << 24; /* an extended key */
    if ((code >> 16) == 0 || GetKeyNameTextA(code, out, size) <= 0) wsprintfA(out, "key %u", key);
    CharLowerA(out);
}

/* A key with its modifiers as the menu shows them, like "ctrl + plus". */
static void comboName(uint32_t key, uint32_t mods, char* out, int size)
{
    char name[32];
    keyName(key, name, sizeof name);
    wsprintfA(out, "%s%s%s%s", (mods & kKeymodCtrl) ? "ctrl + " : "", (mods & kKeymodShift) ? "shift + " : "",
              (mods & kKeymodAlt) ? "alt + " : "", name);
    out[size - 1] = 0;
}

static int isModifier(uint32_t key)
{
    return key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) ||
           key == VK_LWIN || key == VK_RWIN;
}

/* A row's default, as the hover card shows it. */
static void rowDefault(int row, char* out, int size)
{
    const Settings* s = &kDefaults;
    if (row == kRowSlots) wsprintfA(out, "%u", s->slots);
    else if (row == kRowCollapseRows) wsprintfA(out, "%u", s->collapseRows);
    else if (row == kRowPrev) keyName(s->keyPrev, out, size);
    else if (row == kRowNext) keyName(s->keyNext, out, size);
    else if (row == kRowMenuKey) comboName(s->menuKey, s->menuMods, out, size);
    else lstrcpynA(out, *rowFlag(const_cast<Settings*>(s), row) ? "on" : "off", size);
}

/* Greys in the game's fonts. Light grey marks what is chosen and gold what the host set. */
constexpr auto kMenuText = HF_RGBA(207, 207, 207, 255);
constexpr auto kMenuTitle = HF_RGBA(218, 218, 218, 255);
constexpr auto kMenuDim = HF_RGBA(134, 137, 142, 255);
constexpr auto kMenuFaint = HF_RGBA(116, 119, 124, 255);
constexpr auto kMenuLine = HF_RGBA(52, 55, 59, 255);
constexpr auto kMenuGold = HF_RGBA(194, 168, 78, 255);
constexpr auto kMenuNote = HF_RGBA(214, 150, 80, 255);

static int isOver(const HfInput* in, float x0, float y0, float x1, float y1)
{
    return in->x >= x0 && in->x < x1 && in->y >= y0 && in->y < y1;
}

/* Every size in the menu is in the screen's units (1080 high at any resolution) times this. */
constexpr float kMenuScale = 1.17f;
#define K(n) ((n) * kMenuScale)
constexpr auto kMenuHotLine = HF_RGBA(150, 153, 158, 255);   /* an outline under the mouse */
constexpr auto kMenuFocusLine = HF_RGBA(214, 214, 214, 255); /* the outline of a box waiting for a key */

/* Returns 1 when the box is clicked. Looks are 0 plain, 1 chosen (light), 2 an outline (a choice not chosen), 3 the
 * host's choice, 4 off, 5 plain with the focus (waiting for a key). */
static int m_boxHit; /* render thread, set when the mouse is over a box this frame */
static int menuBox(const HfDraw* d, const HfInput* in, float x0, float y0, float x1, float y1, const char* text,
                   int look)
{
    int enabled = look != 3 && look != 4;
    if (isOver(in, x0, y0, x1, y1)) m_boxHit = 1; /* even a disabled box is no place to drag the menu from */
    int over = enabled && isOver(in, x0, y0, x1, y1);
    HfColour fill, line, ink;
    float thick = 1.0f;
    uint32_t face = HF_FACE_BODY;
    switch (look)
    {
    case 1: fill = line = HF_RGBA(212, 212, 212, 255); ink = HF_RGBA(17, 17, 17, 255); face = HF_FACE_TITLE; break;
    case 2: fill = 0; line = HF_RGBA(68, 71, 76, 255); ink = HF_RGBA(133, 136, 141, 255); break;
    case 3: fill = line = HF_RGBA(92, 94, 98, 255); ink = HF_RGBA(26, 26, 26, 255); face = HF_FACE_TITLE; break;
    case 4: fill = 0; line = HF_RGBA(51, 54, 58, 255); ink = HF_RGBA(90, 93, 98, 255); break;
    default: fill = HF_RGBA(42, 44, 48, 255); line = HF_RGBA(68, 71, 76, 255); ink = kMenuText; break;
    }
    if (over && look != 1)
    {
        line = kMenuHotLine;
        ink = HF_RGBA(235, 235, 235, 255);
    }
    if (look == 5)
    {
        line = kMenuFocusLine;
        thick = 2.0f;
    }
    d->rect(x0, y0, x1, y1, fill, line, thick);
    d->text((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, text, K(13.0f), face, HF_ALIGN_CENTRE, ink);
    return over && (in->pressed & HF_MOUSE_LEFT) != 0;
}

/* The co-op mark, a small solid crown centred at x, y. */
static void sharedMark(const HfDraw* d, float x, float y, HfColour colour)
{
    static const HfPoint kCrown[7] = { { 1.5f, 8.6f }, { 1.5f, 2.6f }, { 4.6f, 5.4f }, { 7.0f, 1.2f }, { 9.4f, 5.4f },
                                       { 12.5f, 2.6f }, { 12.5f, 8.6f } };
    HfPoint points[7];
    for (int i = 0; i < 7; i++) points[i] = HfPoint{ x + K(kCrown[i].x - 7.0f), y + K(kCrown[i].y - 5.0f) };
    d->polygon(points, 7, colour);
}

/* 1 when the row's setting differs between a and b. */
static int rowChanged(const Settings* a, const Settings* b, int row)
{
    switch (row)
    {
    case kRowSlots: return a->slots != b->slots;
    case kRowCollapseRows: return a->collapseRows != b->collapseRows;
    case kRowPrev: return a->keyPrev != b->keyPrev;
    case kRowNext: return a->keyNext != b->keyNext;
    case kRowMenuKey: return a->menuKey != b->menuKey || a->menuMods != b->menuMods;
    default: return *rowFlag(const_cast<Settings*>(a), row) != *rowFlag(const_cast<Settings*>(b), row);
    }
}

/* Wraps text at spaces to `width` and returns the y after its last line. With `draw` 0 it only measures. */
static float menuWrap(const HfDraw* d, float x, float y, float width, const char* text, float size, uint32_t face,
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

/* A card at the mouse, kept on the screen. The first line is in the heavier face, or with `light` in the regular face
 * and the descriptions' grey. `body`, when not nullptr, is wrapped under it. */
static void hoverCard(const HfDraw* d, const HfInput* in, const char* first, const char* body, int light)
{
    const float size = K(13.0f), line = size * 1.35f, inset = K(10.0f);
    const uint32_t face = light ? HF_FACE_BODY : HF_FACE_TITLE;
    float width = K(250.0f), inner = width - 2.0f * inset;
    if (body == nullptr) width = d->text_width(first, size, face) + 2.0f * inset;
    float height = K(8.0f) + line +
                   (body != nullptr ? K(3.0f) + menuWrap(d, 0, 0, inner, body, size, HF_FACE_BODY, 0, 0) : 0.0f) +
                   K(6.0f);
    float x = in->x + K(16.0f), y = in->y + K(20.0f);
    if (x + width > d->width - 4.0f) x = in->x - K(16.0f) - width;
    if (y + height > d->height - 4.0f) y = in->y - K(8.0f) - height;
    d->rect(x, y, x + width, y + height, HF_RGBA(27, 29, 32, 250), HF_RGBA(58, 60, 64, 255), 1.0f);
    d->text(x + inset, y + K(8.0f) + size * 0.6f, first, size, face, HF_ALIGN_LEFT,
            light ? HF_RGBA(167, 170, 174, 255) : HF_RGBA(228, 228, 228, 255));
    if (body != nullptr)
        menuWrap(d, x + inset, y + K(8.0f) + line + K(3.0f), inner, body, size, HF_FACE_BODY,
                 HF_RGBA(167, 170, 174, 255), 1);
}

static char g_version[24]; /* version, release date and id from the manifest (menuVersion), "" when unknown */
static char g_released[24];
static char g_id[64];
static float m_wheel; /* render thread, the part of a wheel notch left over on a number row */
static float m_moveX, m_moveY; /* render thread, how far the menu was dragged from the middle */
static int m_dragging;         /* being dragged by its title line */
static float m_grabX, m_grabY; /* the mouse's place when the drag began, less the move */

/* Copies a string field of a small JSON object into out, "" when the object has none. */
static void jsonText(const char* json, const char* key, char* out, size_t size)
{
    char quoted[40];
    out[0] = 0;
    snprintf(quoted, sizeof quoted, "\"%s\"", key);
    const char* v = strstr(json, quoted);
    if (v != nullptr) v = strchr(v + strlen(quoted), ':');
    if (v != nullptr) v = strchr(v, '"');
    if (v == nullptr) return;
    v++;
    size_t n = 0;
    while (v[n] && v[n] != '"' && n < size - 1) n++;
    memcpy(out, v, n);
    out[n] = 0;
}

/* Reads "version", "released" (yyyy-mm-dd) and "id" from the mod's hellforge-mod.json, once at the start. HellForge
 * reads the fields it knows and leaves the others, so "released" can be this mod's own. */
static void menuVersion()
{
    const char* folder = hf->mod_folder(self);
    if (folder == nullptr) return;
    char path[1024];
    wchar_t wide[1024];
    static char text[4096];
    int missing = 0;
    snprintf(path, sizeof path, "%s\\hellforge-mod.json", folder);
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) || !readText(wide, text, sizeof text, &missing)) return;
    jsonText(text, "version", g_version, sizeof g_version);
    jsonText(text, "released", g_released, sizeof g_released);
    jsonText(text, "id", g_id, sizeof g_id);
}

/* The crown's hover card, worded for the player's role now. */
static const char* sharedTitle(const MenuView* v)
{
    return v->hostOn ? "using host configuration" : "shared in co-op";
}
static const char* sharedBody(const MenuView* v)
{
    return v->hostOn ? "this setting uses the host's value while you're in their lobby." :
           v->hosting ? "this setting applies to everyone in your lobby." :
                        "when you host, this setting applies to everyone in your lobby.";
}

static int menuDraw(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    (void)user;
    if (in->closing) return 0;
    MenuView v;
    AcquireSRWLockShared(&g_menuLock);
    v = g_view;
    ReleaseSRWLockShared(&g_menuLock);
    if (m_saved > 0.0f) m_saved -= dt;
    int inGame = g_inGame != 0;
    static const char kOldNote[] = "your settings file from before 0.4.0 is still in your hellforge mods folder "
                                   "(more-stratagem-slots.ini). its settings are copied over these each time the "
                                   "game starts, so anything you change here reverts when you restart. close the "
                                   "game and delete that file to keep your changes.";

    /* as tall as its rows, in the middle of the screen */
    const float width = K(460.0f), pad = K(16.0f), rowH = K(26.0f), headH = K(26.0f), ctlW = K(92.0f);
    const float titleH = K(44.0f);
    float noteH = 0.0f;
    if (v.oldFile) noteH = menuWrap(d, 0, 0, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, 0, 0) + K(8.0f);
    const float height = titleH + 3.0f * headH + kRowCount * rowH + K(14.0f) + noteH + K(22.0f) + K(12.0f);
    /* dragged by its title line, and kept on the screen */
    if (m_dragging && !(in->down & HF_MOUSE_LEFT)) m_dragging = 0;
    if (m_dragging)
    {
        m_moveX = in->x - m_grabX;
        m_moveY = in->y - m_grabY;
    }
    float maxX = (d->width - width) * 0.5f, maxY = (d->height - height) * 0.5f;
    if (maxX < 0.0f) maxX = 0.0f;
    if (maxY < 0.0f) maxY = 0.0f;
    m_moveX = m_moveX < -maxX ? -maxX : m_moveX > maxX ? maxX : m_moveX;
    m_moveY = m_moveY < -maxY ? -maxY : m_moveY > maxY ? maxY : m_moveY;
    const float left = (d->width - width) * 0.5f + m_moveX, right = left + width;
    const float top = (d->height - height) * 0.5f + m_moveY;
    const float bottom = top + height, ctlX = right - pad - ctlW;
    m_boxHit = 0;
    int hit = 0; /* the mouse is over a row this frame, so a press there doesn't drag */
    d->rect(0.0f, 0.0f, d->width, d->height, HF_RGBA(0, 0, 0, 107), 0, 0.0f); /* the dim over the game */
    d->rect(left, top, right, bottom, HF_RGBA(12, 13, 15, 240), HF_RGBA(44, 46, 50, 255), 1.0f);

    /* the title and the version, centred together */
    const char* cardFirst = nullptr; /* the hover card's first line and body, nullptr for none */
    const char* cardBody = nullptr;
    int cardLight = 0; /* the first line in the regular face, dimmed */
    char cardText[64];
    float titleW = d->text_width("more stratagem slots", K(18.0f), HF_FACE_TITLE);
    float versionW = g_version[0] ? d->text_width(g_version, K(13.0f), HF_FACE_BODY) : 0.0f;
    float gap = g_version[0] ? K(8.0f) : 0.0f;
    float tx = (left + right - titleW - gap - versionW) * 0.5f, ty = top + K(25.0f);
    d->text(tx, ty, "more stratagem slots", K(18.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, kMenuTitle);
    if (g_id[0] && !m_dragging && isOver(in, tx - K(2.0f), ty - K(11.0f), tx + titleW + K(2.0f), ty + K(11.0f)))
    {
        cardFirst = g_id; /* the title's hover card shows the mod's id */
        cardLight = 1;
    }
    if (g_version[0])
    {
        float vx = tx + titleW + gap;
        d->text(vx, ty + K(1.5f), g_version, K(13.0f), HF_FACE_BODY, HF_ALIGN_LEFT, kMenuFaint);
        if (g_released[0] && !m_dragging &&
            isOver(in, vx - K(2.0f), ty - K(9.0f), vx + versionW + K(2.0f), ty + K(9.0f)))
        {
            cardFirst = g_released;
            cardLight = 1;
        }
    }

    /* the row waiting for a key takes any key but Esc (which closes the menu), a mouse button or a lone modifier */
    if (m_capture >= 0)
        for (uint32_t i = 0; i < in->key_count && i < 16; i++)
        {
            uint32_t key = in->keys[i];
            if (key == VK_ESCAPE || key == 0 || key > 254 || key == VK_LBUTTON || key == VK_RBUTTON ||
                key == VK_MBUTTON || key == VK_XBUTTON1 || key == VK_XBUTTON2 || isModifier(key))
                continue;
            if (key == VK_ADD) key = VK_OEM_PLUS;
            if (key == VK_SUBTRACT) key = VK_OEM_MINUS;
            if (m_capture == kRowPrev) m_draft.keyPrev = key;
            else if (m_capture == kRowNext) m_draft.keyNext = key;
            else
            {
                m_draft.menuKey = key;
                m_draft.menuMods = modsDown();
            }
            m_capture = -1;
            break;
        }
    int clicked = (in->pressed & HF_MOUSE_LEFT) != 0, used = 0;
    float y = top + titleH;
    for (int row = 0; row < kRowCount; row++)
    {
        if (row == kRowSlots || row == kRowPrev || row == kRowMenuKey) /* "- loadout ----------" */
        {
            const char* group = row == kRowSlots ? "loadout" : row == kRowPrev ? "paging" : "menu";
            float hy = y + headH * 0.5f + K(2.0f), gx = left + pad + K(18.0f);
            d->rect(left + pad, hy, left + pad + K(10.0f), hy + K(1.0f), HF_RGBA(90, 93, 98, 255), 0, 0.0f);
            float gw = d->text(gx, hy, group, K(13.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, kMenuDim);
            d->rect(gx + gw + K(8.0f), hy, right - pad, hy + K(1.0f), kMenuLine, 0, 0.0f);
            y += headH;
        }
        int host = v.hostOn && rowShared(row); /* the host's value while joined */
        float y0 = y, y1 = y + rowH, cy = y + rowH * 0.5f, by0 = cy - K(10.0f), by1 = cy + K(10.0f);
        int onRow = !m_dragging && isOver(in, left, y0, right, y1);
        if (onRow) hit = 1;
        float nameX1 = ctlX - K(6.0f); /* the tip's card shows over the row up to its control, a gap short of it */
        int onName = onRow && in->x < nameX1;
        if (onName) d->rect(left + 1.0f, y0, nameX1, y1, HF_RGBA(29, 31, 35, 255), 0, 0.0f);
        char name[48];
        wsprintfA(name, rowChanged(&m_draft, &v.own, row) ? "%s *" : "%s", kRows[row].label); /* not applied yet */
        float label = d->text(left + K(26.0f), cy, name, K(15.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                              host ? HF_RGBA(143, 146, 150, 255) : kMenuText);
        int onCrown = 0;
        if (rowShared(row))
        {
            float mx = left + K(26.0f) + label + K(14.0f);
            sharedMark(d, mx, cy, host ? kMenuGold : kMenuFaint);
            onCrown = onRow && isOver(in, mx - K(10.0f), cy - K(9.0f), mx + K(10.0f), cy + K(9.0f));
        }
        if (onCrown)
        {
            cardFirst = sharedTitle(&v);
            cardBody = sharedBody(&v);
        }
        else if (onName)
        {
            lstrcpyA(cardText, "default ");
            rowDefault(row, cardText + 8, static_cast<int>(sizeof cardText) - 8);
            cardFirst = cardText;
            cardBody = kRows[row].tip;
        }
        if (inGame && rowWaits(row) && !host)
            d->text(ctlX - K(8.0f), cy, "applied after the mission", K(11.0f), HF_FACE_BODY, HF_ALIGN_RIGHT,
                    kMenuFaint);
        char text[48];
        if (kRows[row].kind == kKindStep)
        {
            uint32_t* value = row == kRowSlots ? &m_draft.slots : &m_draft.collapseRows;
            uint32_t lo = row == kRowSlots ? kGameSlots : 2, hi = row == kRowSlots ? kMaxSlots : kMaxSlots / kPerRow;
            uint32_t shown = host ? v.hostSlots : *value;
            /* wheel up over the row adds one, as on the loadout card's control */
            if (onRow && !host && in->wheel != 0.0f)
            {
                m_wheel += in->wheel;
                for (; m_wheel >= 1.0f; m_wheel -= 1.0f) if (*value < hi) (*value)++;
                for (; m_wheel <= -1.0f; m_wheel += 1.0f) if (*value > lo) (*value)--;
            }
            if (menuBox(d, in, ctlX, by0, ctlX + K(22.0f), by1, "-", !host && *value > lo ? 0 : 4))
            {
                (*value)--;
                used = 1;
            }
            if (menuBox(d, in, ctlX + K(70.0f), by0, ctlX + ctlW, by1, "+", !host && *value < hi ? 0 : 4))
            {
                (*value)++;
                used = 1;
            }
            float nx0 = ctlX + K(25.0f), nx1 = ctlX + K(67.0f);
            int hot = !host && isOver(in, nx0, by0, nx1, by1); /* the number's box gets an outline like a button's */
            d->rect(nx0, by0, nx1, by1, HF_RGBA(22, 23, 26, 255), hot ? kMenuHotLine : HF_RGBA(68, 71, 76, 255), 1.0f);
            wsprintfA(text, "%u", shown);
            d->text((nx0 + nx1) * 0.5f, cy, text, K(13.0f), HF_FACE_TITLE, HF_ALIGN_CENTRE,
                    host ? HF_RGBA(108, 111, 116, 255) : HF_RGBA(214, 214, 214, 255));
        }
        else if (kRows[row].kind == kKindToggle)
        {
            uint8_t* flag = rowFlag(&m_draft, row);
            int on = host ? v.hostLock : *flag;
            int chosen = host ? 3 : 1, other = host ? 4 : 2;
            if (menuBox(d, in, ctlX, by0, ctlX + K(44.5f), by1, "off", on ? other : chosen) && on)
            {
                *flag = 0;
                used = 1;
            }
            if (menuBox(d, in, ctlX + K(47.5f), by0, ctlX + ctlW, by1, "on", on ? chosen : other) && !on)
            {
                *flag = 1;
                used = 1;
            }
        }
        else
        {
            if (m_capture == row && row == kRowMenuKey)
            {
                /* the modifiers held so far, like "ctrl + ..." */
                uint32_t mods = modsDown();
                if (mods == 0) lstrcpyA(text, "press a key");
                else
                    wsprintfA(text, "%s%s%s...", (mods & kKeymodCtrl) ? "ctrl + " : "",
                              (mods & kKeymodShift) ? "shift + " : "", (mods & kKeymodAlt) ? "alt + " : "");
            }
            else if (m_capture == row) lstrcpyA(text, "press a key");
            else if (row == kRowMenuKey) comboName(m_draft.menuKey, m_draft.menuMods, text, sizeof text);
            else keyName(row == kRowPrev ? m_draft.keyPrev : m_draft.keyNext, text, sizeof text);
            if (menuBox(d, in, ctlX, by0, ctlX + ctlW, by1, text, m_capture == row ? 5 : 0))
            {
                m_capture = m_capture == row ? -1 : row;
                used = 1;
            }
        }
        y += rowH;
    }
    if (clicked && !used) m_capture = -1; /* a click elsewhere cancels the wait for a key */
    InterlockedExchange(&g_menuCapturing, m_capture >= 0);

    /* the old file's note, then the legend and the buttons */
    y += K(14.0f);
    if (v.oldFile)
        y = menuWrap(d, left + pad, y, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, kMenuNote, 1) + K(8.0f);
    float fy0 = y, fy1 = y + K(22.0f), fcy = y + K(11.0f);
    sharedMark(d, left + pad + K(7.0f), fcy, v.hostOn ? kMenuGold : kMenuFaint);
    float legendW = d->text(left + pad + K(18.0f), fcy, sharedTitle(&v), K(12.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                             v.hostOn ? HF_RGBA(185, 164, 99, 255) : kMenuDim);
    if (!m_dragging && isOver(in, left + pad, fy0, left + pad + K(18.0f) + legendW, fy1))
    {
        cardFirst = sharedTitle(&v);
        cardBody = sharedBody(&v);
    }
    int changed = memcmp(&m_draft, &v.own, sizeof m_draft) != 0;
    float cx1 = right - pad, cx0 = cx1 - K(54.0f), ax1 = cx0 - K(6.0f), ax0 = ax1 - K(58.0f); /* close, apply */
    float dx1 = ax0 - K(6.0f), dx0 = dx1 - K(70.0f);                                          /* defaults */
    if (menuBox(d, in, cx0, fy0, cx1, fy1, "close", 2)) hf->screen_show(self, g_menuId, 0);
    if (menuBox(d, in, ax0, fy0, ax1, fy1, m_saved > 0.0f ? "saved" : "apply",
                changed && !v.applyPending ? 1 : 4))
    {
        AcquireSRWLockExclusive(&g_menuLock);
        g_apply = m_draft;
        g_applyPending = g_view.applyPending = 1;
        ReleaseSRWLockExclusive(&g_menuLock);
        m_saved = 2.0f;
    }
    if (menuBox(d, in, dx0, fy0, dx1, fy1, "defaults", memcmp(&m_draft, &kDefaults, sizeof m_draft) != 0 ? 2 : 4))
        m_draft = kDefaults;

    /* a press on the menu that no row or box took drags it, which is known only now, with everything drawn */
    if (!m_dragging && (in->pressed & HF_MOUSE_LEFT) && isOver(in, left, top, right, bottom) && !hit && !m_boxHit)
    {
        m_dragging = 1;
        m_grabX = in->x - m_moveX;
        m_grabY = in->y - m_moveY;
    }
    if (cardFirst != nullptr) hoverCard(d, in, cardFirst, cardBody, cardLight); /* last, so it is over everything */
    return 1;
}

static void menuOpened(void* user, int open)
{
    (void)user;
    InterlockedExchange(&g_menuOpen, open);
    if (!open)
    {
        InterlockedExchange(&g_menuCapturing, 0);
        return;
    }
    AcquireSRWLockShared(&g_menuLock);
    m_draft = g_view.own;
    ReleaseSRWLockShared(&g_menuLock);
    m_capture = -1;
    m_saved = 0.0f;
}

void addMenu(const HfApi* api, HfMod* mod)
{
    if (api->size < offsetof(HfApi, screen_show) + sizeof(void*))
    {
        api->log(mod, "no settings menu (HellForge without screens over the game): the settings file still works");
        return;
    }
    menuVersion();
    /* no key of its own, menuKeyTick opens and closes it. Static because the docs say only its name is copied. */
    static const HfScreen screen = { sizeof(HfScreen), "More Stratagem Slots settings", 0, HF_SCREEN_MODAL, nullptr,
                                     menuDraw, menuOpened, nullptr };
    g_menuId = api->add_screen(mod, &screen);
    char name[48];
    comboName(g_own.menuKey, g_own.menuMods, name, sizeof name);
    if (g_menuId == 0) api->log(mod, "no settings menu (the screen was refused; modloader.log says why)");
    else api->log(mod, "settings menu: %s opens and closes it", name);
}

} // namespace mss
