// ---- focus --------------------------------------------------------------------------------------
#include "mss_lo_focus.hpp"

#include "mss_game.hpp"
#include "mss_lo_count.hpp"
#include "mss_lo_hooks.hpp"
#include "mss_lo_strip.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_state.hpp"

using globals::commitCard;
using globals::ctlEditing;
using globals::extra;
using globals::foldAnimate;
using panels::Panel;

namespace
{

// Moves *pos towards `to` by the time since its last step, so the whole way takes
// game::kFoldSeconds at any frame rate. The first call only starts the clock.
void stepTo(float* pos, LONGLONG* tick, float to, int atOnce, LONGLONG now)
{
    static LONGLONG perSecond;
    if (perSecond == 0)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        perSecond = frequency.QuadPart;
    }
    if (*pos == to)
    {
        *tick = 0;
        return;
    }
    if (atOnce)
        *pos = to;
    else if (*tick != 0)
    {
        float step =
            static_cast<float>(static_cast<double>(now - *tick) / static_cast<double>(perSecond)) /
            game::kFoldSeconds;
        if (to > *pos)
            *pos = *pos + step < to ? *pos + step : to;
        else
            *pos = *pos - step > to ? *pos - step : to;
    }
    *tick = *pos == to ? 0 : now;
}

} // namespace

namespace focus
{

void setState(uint8_t* widget, uint16_t bit, int on)
{
    uint16_t state;
    uint16_t now;
    memcpy(&state, widget + game::kWidgetState, 2);
    now = on ? static_cast<uint16_t>(state | bit) : static_cast<uint16_t>(state & ~bit);
    if (now == state)
        return;
    memcpy(widget + game::kWidgetState, &now, 2);
    game::applyState(widget);
}

int isLocked(const uint8_t* widget)
{
    uint16_t state;
    memcpy(&state, widget + game::kWidgetState, 2);
    return (state & game::kStateLocked) != 0;
}

// The game's focus goes to its slot 4, drawn unfocused, and extra slot k is drawn focused in its
// place.
void setExtra(Panel* p, int k)
{
    if (p->focus >= 0)
        setState(panels::extraWidget(p, static_cast<uint32_t>(p->focus)), game::kStateFocus, 0);
    original::setFocus(p->panel, game::kGameSlots - 1);
    setState(panels::gameSlot(p->panel, game::kGameSlots - 1), game::kStateFocus, 0);
    p->focus = k;
    setState(panels::extraWidget(p, static_cast<uint32_t>(k)), game::kStateFocus, 1);
    if (p->stripFocus)
    {
        p->stripFocus = 0;
        strip::draw(p);
    }
}

// The same for the fold strip. loadout::navHook gives the select button to the strip while it has
// the focus.
void setStrip(Panel* p)
{
    if (p->focus >= 0)
        setState(panels::extraWidget(p, static_cast<uint32_t>(p->focus)), game::kStateFocus, 0);
    p->focus = -1;
    original::setFocus(p->panel, game::kGameSlots - 1);
    setState(panels::gameSlot(p->panel, game::kGameSlots - 1), game::kStateFocus, 0);
    p->stripFocus = 1;
    strip::draw(p);
}

// Clears the game's focus too, so its next SetFocus starts from none (its slot 4 is already drawn
// unfocused).
void clear(Panel* p)
{
    if (p->focus < 0 && !p->stripFocus)
        return;
    if (p->focus >= 0)
        setState(panels::extraWidget(p, static_cast<uint32_t>(p->focus)), game::kStateFocus, 0);
    p->focus = -1;
    if (p->stripFocus)
    {
        p->stripFocus = 0;
        strip::draw(p);
    }
    game::put32(p->panel + game::kPanelFocus, 0xFFFFFFFFu);
    game::put32(p->panel + game::kPanelPrevFocus, 0xFFFFFFFFu);
}

} // namespace focus

namespace strip
{

// Steps the panel's rows and the strip towards where the fold puts them (see "the fold strip").
// They get there at once with collapse_animate off and while the picker has the card, where the
// rows are not in their places anyway. A slot that goes out of sight loses the focus.
void syncFold(Panel* p)
{
    if (!p->built)
        return;
    float foldTo = isFolded(p) ? 0.0f : 1.0f;
    float stripTo = p->stripOk ? 1.0f : 0.0f;
    if (p->foldPos == foldTo && p->stripPos == stripTo)
    {
        p->foldTick = p->stripTick = 0;
        return;
    }
    if (foldTo == 0.0f && p->focus >= 0)
        focus::clear(p);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int atOnce = p->pickRow >= 0 || !foldAnimate;
    stepTo(&p->foldPos, &p->foldTick, foldTo, atOnce, now.QuadPart);
    stepTo(&p->stripPos, &p->stripTick, stripTo, atOnce, now.QuadPart);
    panels::placeSlots(p, p->pickRow);
}

} // namespace strip

namespace panels
{

// Checks each frame whether the strip is in use and the control shown. The card's local flag comes
// with its refresh, after its build, and a host's arrival hides the control. The strip is in place
// at once the first time after a build and slides after that.
void syncState(Panel* p)
{
    int strip = strip::wanted(p);
    int ctl = control::isShown(p);
    if (strip != p->stripOk || ctl != p->ctlShown || !p->synced)
    {
        if (strip && !p->stripOk)
        {
            p->folded = 1; // comes back into use folded
            p->foldPos = 0.0f;
        }
        if (!strip && p->stripFocus)
            focus::clear(p);
        p->stripOk = strip;
        if (!p->synced)
            p->stripPos = strip ? 1.0f : 0.0f;
        if (!ctl && ctlEditing && p->panel[game::kPanelExpanded])
            control::editEnd(0);
        placeSlots(p, p->pickRow);
    }
    p->synced = 1;
}

// The slot count changed while the card is up. Slots taken away are emptied, and the local card's
// record is committed again (loadout::commitAgain) to cut its picks.
void recount(Panel* p)
{
    uint32_t was = p->extra;
    p->extra = extra;
    p->rows = (slotCount(p) - 1) / game::kPerRow;
    for (uint32_t k = p->extra; k < was; k++)
        if (game::get32(extraWidget(p, k) + game::kWidgetType) != 0)
            game::widgetSetType(extraWidget(p, k), 0);
    if (p->focus >= static_cast<int>(p->extra))
        focus::clear(p);
    p->hover = -1;
    LOG_ONCE(logs::kFold,
             "panel %p: %u -> %u extra slots on the open card",
             static_cast<void*>(p->panel),
             was,
             p->extra);
    const uint8_t* loadout = reinterpret_cast<const uint8_t*>(
        static_cast<uintptr_t>(game::get64(p->panel + game::kPanelShown)));
    uint8_t* card = p->panel - game::kCardPanel;
    if (p->extra < was && game::commitBroadcast != nullptr && loadout != nullptr &&
        loadout::localRecord(loadout) &&
        game::get64(card + game::kCardRecord) ==
            static_cast<uint64_t>(reinterpret_cast<uintptr_t>(loadout)))
        commitCard = card;
    placeSlots(p, p->pickRow);
    syncState(p);
    strip::syncFold(p);
}

} // namespace panels

namespace strip
{

void toggleFold(Panel* p)
{
    p->folded = !p->folded;
    game::playSound(0, game::kSoundSelect);
    LOG_ONCE(logs::kFold,
             "fold strip of panel %p: %s",
             static_cast<void*>(p->panel),
             p->folded ? "folded" : "unfolded");
    syncFold(p);
}

} // namespace strip
