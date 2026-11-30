// ---- the count control --------------------------------------------------------------------------
#include "mss_lo_count.hpp"

#include "mss_apply.hpp"
#include "mss_game.hpp"
#include "mss_lo_strip.hpp"
#include "mss_mi_label.hpp"
#include "mss_state.hpp"

using globals::ctlClicked;
using globals::ctlEditing;
using globals::ctlEditSeen;
using globals::ctlWheelSteps;
using globals::ctlWheelUntil;
using globals::foldOn;
using globals::frameOn;
using globals::keyboardOk;
using globals::slots;
using globals::typedHead;
using globals::typedKeys;
using globals::typedLock;
using globals::typedTail;
using panels::Panel;

namespace
{

char ctlTyped[4]; // the digits typed so far

// look: 0 plain, 1 hovered, 2 being typed into (yellow), 3 off (grey).
void drawPart(Panel* p, int part, int look)
{
    if (look == p->ctlLooks[part])
        return;
    p->ctlLooks[part] = look;
    static const float kText[4][3] = {{0.694f, 0.694f, 0.694f},
                                      {1.0f, 1.0f, 1.0f},
                                      {1.0f, 0.914f, 0.0f},
                                      {0.35f, 0.35f, 0.35f}};
    static const float kFill[4][3] = {{0.141f, 0.141f, 0.141f},
                                      {0.2f, 0.2f, 0.2f},
                                      {0.2f, 0.2f, 0.2f},
                                      {0.141f, 0.141f, 0.141f}};
    static const float kFrame[4][3] = {{0.4f, 0.4f, 0.4f},
                                       {1.0f, 1.0f, 1.0f},
                                       {1.0f, 0.914f, 0.0f},
                                       {0.25f, 0.25f, 0.25f}};
    uint8_t* base = p->ctl + CTL_PART(part);
    game::nodeSetColor(base + game::kCtlPartText, kText[look]);
    game::nodeSetColor(base + game::kCtlPartFill, kFill[look]);
    if (frameOn)
    {
        uint8_t* frame = base + game::kCtlPartFrame;
        float thick = look == 1 || look == 2 ? 3.0f : 2.0f;
        game::nodeSetColor(frame, kFrame[look]);
        memcpy(frame + game::kFrameThickness, &thick, 4);
        game::frameLayout(frame);
    }
}

// One part of the bar. 0 when one of its nodes got another UI context than `want`.
int buildPart(uint8_t* bar, int part, float x, float width, uint64_t want)
{
    uint8_t* box = bar + CTL_PART(part);
    uint8_t* fill = box + game::kCtlPartFill;
    uint8_t* text = box + game::kCtlPartText;
    uint8_t* frame = box + game::kCtlPartFrame;
    game::nodeInit(box, game::kNodeKindBox);
    game::nodeInit(fill, game::kNodeKindFill);
    game::put32(fill + game::kFillImage, 0xFFFFFFFFu);
    game::textInit(text);
    if (frameOn)
        game::frameInit(frame, game::kLayerCardFrame);
    if (game::get64(box + game::kNodeContext) != want ||
        game::get64(fill + game::kNodeContext) != want ||
        game::get64(text + game::kNodeContext) != want ||
        (frameOn && game::get64(frame + game::kNodeContext) != want))
        return 0;
    game::nodeSetSize(box, game::vec2(width, game::kStripHeight));
    game::nodeSetPivot(box, 0);
    game::nodeSetAnchor(box, 0);
    game::nodeSetPosition(box, game::vec2(x, 0.0f));
    game::nodeSetSize(fill, game::vec2(width - 2.0f * game::kSlotInset, game::kStripFillHeight));
    game::nodeSetPosition(fill, game::vec2(game::kSlotInset, game::kSlotInset));
    game::nodeSetAlpha(fill, 1.0f);
    game::nodeSetLayer(fill, game::kLayerCardFill);
    game::nodeAddChild(box, fill, 0);
    if (frameOn)
    {
        float thick = 2.0f;
        float gap = game::kStripSideGap;
        memcpy(frame + game::kFrameThickness, &thick, 4);
        memcpy(frame + game::kFrameSideGap, &gap, 4);
        game::nodeSetSize(frame, game::vec2(width, game::kStripHeight));
        game::nodeSetAlpha(frame, 1.0f);
        game::nodeAddChild(box, frame, 0);
        game::frameLayout(frame);
    }
    game::textFont(text, game::kTextStyleRow, 1, 1, 1.0f, 0);
    game::nodeSetPivot(text, game::vec2(0.5f, 0.5f));
    game::nodeSetAnchor(text, game::vec2(0.5f, 0.5f));
    game::nodeSetAlpha(text, 1.0f);
    game::nodeSetLayer(text, game::kLayerCardText);
    game::nodeAddChild(box, text, 0);
    game::nodeAddChild(bar, box, 0);
    return 1;
}

void editKeys()
{
    for (;;)
    {
        uint32_t key = 0;
        AcquireSRWLockExclusive(&typedLock);
        int any = typedTail != typedHead;
        if (any)
            key = typedKeys[typedTail++ % 16];
        ReleaseSRWLockExclusive(&typedLock);
        if (!any)
            break;
        if (!ctlEditing)
            continue;
        int digit = key >= '0' && key <= '9'                 ? static_cast<int>(key - '0')
                    : key >= VK_NUMPAD0 && key <= VK_NUMPAD9 ? static_cast<int>(key - VK_NUMPAD0)
                                                             : -1;
        size_t len = strlen(ctlTyped);
        if (digit >= 0 && len < 2)
        {
            ctlTyped[len] = static_cast<char>('0' + digit);
            ctlTyped[len + 1] = 0;
        }
        else if (key == VK_BACK && len > 0)
            ctlTyped[len - 1] = 0;
        else if (key == VK_RETURN)
            control::editEnd(1);
        else if (key == VK_ESCAPE)
            control::editEnd(0);
    }
}

} // namespace

namespace globals
{

// A bar under the strip on the local player's card with "-", the count and "+". A click on - or +,
// the mouse wheel over the bar, or a number typed after a click on the count changes the player's
// own slots as the settings menu does (saved, then in force), and every card follows at once
// (recount). Grey during a mission and at 4 or 20, not there while joined. Mouse only, with the
// keyboard for typing. Made like the strip, from nodes of the game's own.

// GetTickCount64: the mouse hook takes the wheel for the bar until then
volatile LONG64 ctlWheelUntil;
volatile LONG ctlWheelSteps; // + up, - down
volatile LONG ctlEditing;    // the count is being typed, so the keyboard hook takes every key
// GetTickCount64 of the last update that saw it (the hook lets go 250 ms on)
volatile LONG64 ctlEditSeen;

} // namespace globals

namespace globals
{

volatile LONG ctlClicked; // the mouse hook saw a left click (a click elsewhere ends the typing)
int keyboardOk;           // the keyboard hook is in (typing needs it)
// Keys the keyboard hook took while typing. The hook's thread writes the ring, the game thread
// reads it.
SRWLOCK typedLock = SRWLOCK_INIT;
uint32_t typedKeys[16];
uint32_t typedHead;
uint32_t typedTail;

} // namespace globals

namespace control
{

void draw(Panel* p)
{
    if (!p->ctlOk)
        return;
    char text[8];
    if (ctlEditing)
        wsprintfA(text, "%s_", ctlTyped);
    else
        wsprintfA(text, "%u", slots);
    // only when it changed
    label::setText(p->ctl + CTL_PART(game::kCtlCountPart) + game::kCtlPartText, text);
    int locked = settings::countLocked();
    int minusOn = !locked && slots > game::kGameSlots;
    int plusOn = !locked && slots < game::kMaxSlots;
    drawPart(p, game::kCtlMinusPart, !minusOn ? 3 : p->ctlHover == game::kCtlMinusPart ? 1 : 0);
    drawPart(p, game::kCtlPlusPart, !plusOn ? 3 : p->ctlHover == game::kCtlPlusPart ? 1 : 0);
    drawPart(p,
             game::kCtlCountPart,
             locked                               ? 3
             : ctlEditing                         ? 2
             : p->ctlHover == game::kCtlCountPart ? 1
                                                  : 0);
}

void build(Panel* p, uint64_t want, const char* how)
{
    p->ctlOk = p->ctlShown = 0;
    p->ctlHover = -1;
    p->ctlLooks[0] = p->ctlLooks[1] = p->ctlLooks[2] = -1;
    if (!foldOn)
        return; // the strip's code, for boxes, rectangles and text
    uint8_t* bar = p->ctl;
    memset(bar, 0, game::kCtlBytes);
    game::nodeInit(bar, game::kNodeKindBox);
    const float gap = game::kSlotPitch - 80.0f; // 5, as between two slots
    if (game::get64(bar + game::kNodeContext) != want ||
        !buildPart(bar, game::kCtlMinusPart, 0.0f, game::kCtlBtn, want) ||
        !buildPart(bar,
                   game::kCtlCountPart,
                   game::kCtlBtn + gap,
                   game::kStripWidth - 2.0f * (game::kCtlBtn + gap),
                   want) ||
        !buildPart(bar, game::kCtlPlusPart, game::kStripWidth - game::kCtlBtn, game::kCtlBtn, want))
    {
        LOG_ONCE(logs::kBuild,
                 "panel %p (%s): the count control got another UI context; none",
                 static_cast<void*>(p->panel),
                 how);
        return;
    }
    game::nodeSetSize(bar, game::vec2(game::kStripWidth, game::kStripHeight));
    game::nodeSetPivot(bar, 0);
    game::nodeSetAnchor(bar, 0);
    game::nodeAddChild(p->panel, bar, 0); // placed by panels::placeSlots
    // texts once linked, as the strip's
    label::setText(bar + CTL_PART(game::kCtlMinusPart) + game::kCtlPartText, "-");
    label::setText(bar + CTL_PART(game::kCtlPlusPart) + game::kCtlPartText, "+");
    p->ctlOk = 1;
    draw(p);
}

// Typing the count starts with a click on it. Enter or a click elsewhere puts the number in, Esc
// drops it. While typing, the keyboard hook (on the wheel's thread) takes every key before the game
// sees it, Windows keys and Alt+Tab aside. It lets go by itself if the card stops updating.
void editEnd(int keep)
{
    if (!ctlEditing)
        return;
    InterlockedExchange(&ctlEditing, 0);
    if (keep && ctlTyped[0] != 0)
    {
        uint32_t n = 0;
        for (const char* d = ctlTyped; *d; d++)
            n = n * 10 + static_cast<uint32_t>(*d - '0');
        n = n < game::kGameSlots ? game::kGameSlots : n > game::kMaxSlots ? game::kMaxSlots : n;
        settings::setCount(n);
        // a number put in: the stratagem picker's sound for a pick
        game::playSound(0, game::kSoundPicked);
    }
    ctlTyped[0] = 0;
}

// Runs every frame, from the local card's hover.
void update(Panel* p, uint8_t* cursor, uint8_t cursorOff)
{
    // While a part waits for its layout (a frame drawn thicker or thinner makes its box wait a
    // frame), the hover stays as it was, as the strip's does: tested then, it would drop, draw the
    // frame back, and flicker.
    int waiting = (game::get32(p->ctl + game::kNodeFlags) & game::kNodeUnplaced) != 0;
    for (int part = 0; part < 3 && !waiting; part++)
        waiting =
            (game::get32(p->ctl + CTL_PART(part) + game::kNodeFlags) & game::kNodeUnplaced) != 0 ||
            (frameOn &&
             (game::get32(p->ctl + CTL_PART(part) + game::kCtlPartFrame + game::kNodeFlags) &
              game::kNodeUnplaced) != 0);
    int over = waiting ? p->ctlHover : -1;
    if (!waiting && !cursorOff)
        for (int part = 0; part < 3 && over < 0; part++)
            if (game::cursorOver(cursor, p->ctl + CTL_PART(part), 0))
                over = part;
    if (cursorOff)
        over = -1;
    // onto a part: a slot's hover sound
    if (over >= 0 && over != p->ctlHover)
        game::playSound(0, game::kSoundMove);
    p->ctlHover = over;
    int locked = settings::countLocked();
    if (locked)
        editEnd(0);
    ULONGLONG ms = GetTickCount64();
    InterlockedExchange64(&ctlWheelUntil,
                          over >= 0 && !locked ? static_cast<LONG64>(ms + 250u) : 0);
    LONG steps = InterlockedExchange(&ctlWheelSteps, 0);
    if (steps != 0 && !locked)
    {
        editEnd(0);
        int want = static_cast<int>(settings::ownSlots()) + steps;
        want = want < static_cast<int>(game::kGameSlots)  ? static_cast<int>(game::kGameSlots)
               : want > static_cast<int>(game::kMaxSlots) ? static_cast<int>(game::kMaxSlots)
                                                          : want;
        if (settings::setCount(static_cast<uint32_t>(want)))
            game::playSound(0, game::kSoundMove);
    }
    InterlockedExchange64(&ctlEditSeen, static_cast<LONG64>(ms));
    editKeys();
    // a click anywhere but on the count puts the number in (one on the count is click's)
    if (InterlockedExchange(&ctlClicked, 0) && ctlEditing && over != game::kCtlCountPart)
        editEnd(1);
    draw(p);
}

// A click on the local card, from loadout::navHook. 1 if the bar took it.
int click(Panel* p)
{
    int part = isShown(p) ? p->ctlHover : -1;
    if (part != game::kCtlCountPart)
        editEnd(1);
    if (part < 0 || settings::countLocked())
        return part >= 0;
    if (part == game::kCtlCountPart)
    {
        if (ctlEditing)
            editEnd(1);
        else if (keyboardOk)
        {
            ctlTyped[0] = 0;
            AcquireSRWLockExclusive(&typedLock);
            typedTail = typedHead; // nothing from before
            ReleaseSRWLockExclusive(&typedLock);
            InterlockedExchange64(&ctlEditSeen, static_cast<LONG64>(GetTickCount64()));
            InterlockedExchange(&ctlClicked, 0);
            InterlockedExchange(&ctlEditing, 1);
            game::playSound(0, game::kSoundSelect);
        }
    }
    else if (settings::setCount(settings::ownSlots() +
                                (part == game::kCtlPlusPart ? 1u : static_cast<uint32_t>(-1))))
        game::playSound(0, game::kSoundPicked); // as a typed number put in
    draw(p);
    return 1;
}

} // namespace control
