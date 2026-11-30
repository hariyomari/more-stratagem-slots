/* ---- the count control ------------------------------------------------------------------------------------------- */
#include "mss_lo_count.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_strip.hpp"
#include "mss_mi_label.hpp"
#include "mss_apply.hpp"

namespace mss
{

/* A bar under the strip on the local player's card with "-", the count and "+". A click on - or +, the mouse wheel
 * over the bar, or a number typed after a click on the count changes the player's own slots as the settings menu does
 * (saved, then in force), and every card follows at once (recount). Grey during a mission and at 4 or 20, not there
 * while joined. Mouse only, with the keyboard for typing. Made like the strip, from nodes of the game's own. */

volatile LONG64 g_ctlWheelUntil; /* GetTickCount64: the mouse hook takes the wheel for the bar until then */
volatile LONG g_ctlWheelSteps;   /* + up, - down */
volatile LONG g_ctlEditing; /* the count is being typed, so the keyboard hook takes every key */
volatile LONG64 g_ctlEditSeen; /* GetTickCount64 of the last update that saw it (the hook lets go 250 ms on) */
static char g_ctlTyped[4]; /* the digits typed so far */
volatile LONG g_ctlClicked; /* the mouse hook saw a left click (a click elsewhere ends the typing) */
int g_keyboardOk;           /* the keyboard hook is in (typing needs it) */
/* Keys the keyboard hook took while typing. The hook's thread writes the ring, the game thread reads it. */
SRWLOCK g_typedLock = SRWLOCK_INIT;
uint32_t g_typedKeys[16], g_typedHead, g_typedTail;

/* look: 0 plain, 1 hovered, 2 being typed into (yellow), 3 off (grey). */
static void ctlPartDraw(Panel* p, int part, int look)
{
    if (look == p->ctlLooks[part]) return;
    p->ctlLooks[part] = look;
    static const float kText[4][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                       { 0.35f, 0.35f, 0.35f } };
    static const float kFill[4][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f },
                                       { 0.141f, 0.141f, 0.141f } };
    static const float kFrame[4][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                        { 0.25f, 0.25f, 0.25f } };
    uint8_t* base = p->ctl + CTL_PART(part);
    nodeSetColor(base + kCtlPartText, kText[look]);
    nodeSetColor(base + kCtlPartFill, kFill[look]);
    if (g_frameOn)
    {
        uint8_t* frame = base + kCtlPartFrame;
        float thick = look == 1 || look == 2 ? 3.0f : 2.0f;
        nodeSetColor(frame, kFrame[look]);
        memcpy(frame + kFrameThickness, &thick, 4);
        frameLayout(frame);
    }
}

void ctlDraw(Panel* p)
{
    if (!p->ctlOk) return;
    char text[8];
    if (g_ctlEditing) wsprintfA(text, "%s_", g_ctlTyped);
    else wsprintfA(text, "%u", g_slots);
    labelText(p->ctl + CTL_PART(kCtlCountPart) + kCtlPartText, text); /* only when it changed */
    int locked = countLocked();
    int minusOn = !locked && g_slots > kGameSlots, plusOn = !locked && g_slots < kMaxSlots;
    ctlPartDraw(p, kCtlMinusPart, !minusOn ? 3 : p->ctlHover == kCtlMinusPart ? 1 : 0);
    ctlPartDraw(p, kCtlPlusPart, !plusOn ? 3 : p->ctlHover == kCtlPlusPart ? 1 : 0);
    ctlPartDraw(p, kCtlCountPart, locked ? 3 : g_ctlEditing ? 2 : p->ctlHover == kCtlCountPart ? 1 : 0);
}

/* One part of the bar. 0 when one of its nodes got another UI context than `want`. */
static int ctlPart(uint8_t* bar, int part, float x, float width, uint64_t want)
{
    uint8_t *box = bar + CTL_PART(part), *fill = box + kCtlPartFill, *text = box + kCtlPartText,
            *frame = box + kCtlPartFrame;
    nodeInit(box, kNodeKindBox);
    nodeInit(fill, kNodeKindFill);
    put32(fill + kFillImage, 0xFFFFFFFFu);
    textInit(text);
    if (g_frameOn) frameInit(frame, kLayerCardFrame);
    if (get64(box + kNodeContext) != want || get64(fill + kNodeContext) != want || get64(text + kNodeContext) != want ||
        (g_frameOn && get64(frame + kNodeContext) != want))
        return 0;
    nodeSetSize(box, vec2(width, kStripHeight));
    nodeSetPivot(box, 0);
    nodeSetAnchor(box, 0);
    nodeSetPosition(box, vec2(x, 0.0f));
    nodeSetSize(fill, vec2(width - 2.0f * kSlotInset, kStripFillHeight));
    nodeSetPosition(fill, vec2(kSlotInset, kSlotInset));
    nodeSetAlpha(fill, 1.0f);
    nodeSetLayer(fill, kLayerCardFill);
    nodeAddChild(box, fill, 0);
    if (g_frameOn)
    {
        float thick = 2.0f, gap = kStripSideGap;
        memcpy(frame + kFrameThickness, &thick, 4);
        memcpy(frame + kFrameSideGap, &gap, 4);
        nodeSetSize(frame, vec2(width, kStripHeight));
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
    nodeAddChild(bar, box, 0);
    return 1;
}

void buildCtl(Panel* p, uint64_t want, const char* how)
{
    p->ctlOk = p->ctlShown = 0;
    p->ctlHover = -1;
    p->ctlLooks[0] = p->ctlLooks[1] = p->ctlLooks[2] = -1;
    if (!g_foldOn) return; /* the strip's code, for boxes, rectangles and text */
    uint8_t* bar = p->ctl;
    memset(bar, 0, kCtlBytes);
    nodeInit(bar, kNodeKindBox);
    const float gap = kSlotPitch - 80.0f; /* 5, as between two slots */
    if (get64(bar + kNodeContext) != want || !ctlPart(bar, kCtlMinusPart, 0.0f, kCtlBtn, want) ||
        !ctlPart(bar, kCtlCountPart, kCtlBtn + gap, kStripWidth - 2.0f * (kCtlBtn + gap), want) ||
        !ctlPart(bar, kCtlPlusPart, kStripWidth - kCtlBtn, kCtlBtn, want))
    {
        LOG_ONCE(kLogBuild, "panel %p (%s): the count control got another UI context; none",
                 static_cast<void*>(p->panel), how);
        return;
    }
    nodeSetSize(bar, vec2(kStripWidth, kStripHeight));
    nodeSetPivot(bar, 0);
    nodeSetAnchor(bar, 0);
    nodeAddChild(p->panel, bar, 0); /* placed by placeSlots */
    labelText(bar + CTL_PART(kCtlMinusPart) + kCtlPartText, "-"); /* texts once linked, as the strip's */
    labelText(bar + CTL_PART(kCtlPlusPart) + kCtlPartText, "+");
    p->ctlOk = 1;
    ctlDraw(p);
}

/* Typing the count starts with a click on it. Enter or a click elsewhere puts the number in, Esc drops it. While
 * typing, the keyboard hook (on the wheel's thread) takes every key before the game sees it, Windows keys and Alt+Tab
 * aside. It lets go by itself if the card stops updating. */
void ctlEditEnd(int keep)
{
    if (!g_ctlEditing) return;
    InterlockedExchange(&g_ctlEditing, 0);
    if (keep && g_ctlTyped[0] != 0)
    {
        uint32_t n = 0;
        for (const char* d = g_ctlTyped; *d; d++) n = n * 10 + static_cast<uint32_t>(*d - '0');
        n = n < kGameSlots ? kGameSlots : n > kMaxSlots ? kMaxSlots : n;
        setCount(n);
        playSound(0, kSoundPicked); /* a number put in: the stratagem picker's sound for a pick */
    }
    g_ctlTyped[0] = 0;
}

static void ctlEditKeys()
{
    for (;;)
    {
        uint32_t key = 0;
        AcquireSRWLockExclusive(&g_typedLock);
        int any = g_typedTail != g_typedHead;
        if (any) key = g_typedKeys[g_typedTail++ % 16];
        ReleaseSRWLockExclusive(&g_typedLock);
        if (!any) break;
        if (!g_ctlEditing) continue;
        int digit = key >= '0' && key <= '9' ? static_cast<int>(key - '0') : key >= VK_NUMPAD0 && key <= VK_NUMPAD9 ?
                    static_cast<int>(key - VK_NUMPAD0) : -1;
        size_t len = strlen(g_ctlTyped);
        if (digit >= 0 && len < 2)
        {
            g_ctlTyped[len] = static_cast<char>('0' + digit);
            g_ctlTyped[len + 1] = 0;
        }
        else if (key == VK_BACK && len > 0) g_ctlTyped[len - 1] = 0;
        else if (key == VK_RETURN) ctlEditEnd(1);
        else if (key == VK_ESCAPE) ctlEditEnd(0);
    }
}

/* Runs every frame, from the local card's hover. */
void ctlUpdate(Panel* p, uint8_t* cursor, uint8_t cursorOff)
{
    /* While a part waits for its layout (a frame drawn thicker or thinner makes its box wait a frame), the hover stays
     * as it was, as the strip's does: tested then, it would drop, draw the frame back, and flicker. */
    int waiting = (get32(p->ctl + kNodeFlags) & kNodeUnplaced) != 0;
    for (int part = 0; part < 3 && !waiting; part++)
        waiting = (get32(p->ctl + CTL_PART(part) + kNodeFlags) & kNodeUnplaced) != 0 ||
                  (g_frameOn && (get32(p->ctl + CTL_PART(part) + kCtlPartFrame + kNodeFlags) & kNodeUnplaced) != 0);
    int over = waiting ? p->ctlHover : -1;
    if (!waiting && !cursorOff)
        for (int part = 0; part < 3 && over < 0; part++)
            if (cursorOver(cursor, p->ctl + CTL_PART(part), 0)) over = part;
    if (cursorOff) over = -1;
    if (over >= 0 && over != p->ctlHover) playSound(0, kSoundMove); /* onto a part: a slot's hover sound */
    p->ctlHover = over;
    int locked = countLocked();
    if (locked) ctlEditEnd(0);
    ULONGLONG ms = GetTickCount64();
    InterlockedExchange64(&g_ctlWheelUntil, over >= 0 && !locked ? static_cast<LONG64>(ms + 250u) : 0);
    LONG steps = InterlockedExchange(&g_ctlWheelSteps, 0);
    if (steps != 0 && !locked)
    {
        ctlEditEnd(0);
        int want = static_cast<int>(ownSlots()) + steps;
        want = want < static_cast<int>(kGameSlots) ? static_cast<int>(kGameSlots) :
               want > static_cast<int>(kMaxSlots) ? static_cast<int>(kMaxSlots) : want;
        if (setCount(static_cast<uint32_t>(want))) playSound(0, kSoundMove);
    }
    InterlockedExchange64(&g_ctlEditSeen, static_cast<LONG64>(ms));
    ctlEditKeys();
    /* a click anywhere but on the count puts the number in (one on the count is ctlClick's) */
    if (InterlockedExchange(&g_ctlClicked, 0) && g_ctlEditing && over != kCtlCountPart) ctlEditEnd(1);
    ctlDraw(p);
}

/* A click on the local card, from navHook. 1 if the bar took it. */
int ctlClick(Panel* p)
{
    int part = isCtlShown(p) ? p->ctlHover : -1;
    if (part != kCtlCountPart) ctlEditEnd(1);
    if (part < 0 || countLocked()) return part >= 0;
    if (part == kCtlCountPart)
    {
        if (g_ctlEditing) ctlEditEnd(1);
        else if (g_keyboardOk)
        {
            g_ctlTyped[0] = 0;
            AcquireSRWLockExclusive(&g_typedLock);
            g_typedTail = g_typedHead; /* nothing from before */
            ReleaseSRWLockExclusive(&g_typedLock);
            InterlockedExchange64(&g_ctlEditSeen, static_cast<LONG64>(GetTickCount64()));
            InterlockedExchange(&g_ctlClicked, 0);
            InterlockedExchange(&g_ctlEditing, 1);
            playSound(0, kSoundSelect);
        }
    }
    else if (setCount(ownSlots() + (part == kCtlPlusPart ? 1u : static_cast<uint32_t>(-1))))
        playSound(0, kSoundPicked); /* as a typed number put in */
    ctlDraw(p);
    return 1;
}

} // namespace mss
