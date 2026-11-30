// ---- the fold strip -----------------------------------------------------------------------------
#include "mss_lo_strip.hpp"

#include "mss_apply.hpp"
#include "mss_game.hpp"
#include "mss_mi_label.hpp"
#include "mss_state.hpp"

using globals::foldOn;
using globals::foldSet;
using globals::frameOn;
using panels::Panel;

namespace globals
{

// A loadout of collapse_rows rows or more (2 by default, so more than 8 slots) has a strip under
// its slots unless collapse is off. Folded, the card shows the game's four and the strip ("SHOW
// [+12]"). A click on the strip, or the select button with the focus on it, shows the other rows
// above it ("HIDE [-12]"). So the card is only tall while the player wants to see the rows. The
// equipment row is anchored to the panel's top, and whatever another mod draws by it goes up with
// every row (Dedicated Melee Slot's pick box left the screen with 16 slots and more). Every card
// has its own fold, the other players' too (their strips show it and take no input), and starts
// folded at each build of the loadout screen. LoadoutCard_BuildPanel runs once for each card of
// each screen (two visits in one session built the cards twice, at new addresses), and it is the
// only code that zeroes the panel's shown loadout. A panel is laid out in the hooks that are given
// it (syncFold), never from the table, as an entry outlives it. The rows open and close over
// game::kFoldSeconds unless collapse_animate is off. syncFold moves foldPos towards the fold every
// frame until it is there (the card's update calls the hover hook every frame). The game has tweens
// of its own for a node's place, size and alpha, but a tween holds its node until it ends, and the
// extra slots are not the game's to tear down.
// Research: research/loadout-fold-findings.md.

// the local card to commit again at its next hover (see "the count's changes on the local card")
uint8_t* commitCard;

} // namespace globals

namespace control
{

// On the local player's card, outside the picker. Not while joined, as the host's count is
// everyone's.
int isShown(const Panel* p)
{
    return p->ctlOk && p->panel[game::kPanelExpanded] && p->pickRow < 0 && !settings::countHidden();
}

} // namespace control

namespace strip
{

// The frame's colours are a slot widget's own, plain, hovered and focused, and so is how thick it
// is (SlotWidget_ApplyState, which lays the frame out again after it too). The text takes the same
// colours.
void draw(Panel* p)
{
    if (!p->stripOk)
        return;
    char text[24];
    wsprintfA(text, isFolded(p) ? "SHOW [+%u]" : "HIDE [-%u]", p->extra);
    label::setText(p->strip + game::kStripText, text);
    int look = p->stripFocus ? 2 : p->stripHover ? 1 : 0;
    if (look == p->stripLook)
        return;
    p->stripLook = look;
    static const float kText[3][3] = {{0.694f, 0.694f, 0.694f},
                                      {1.0f, 1.0f, 1.0f},
                                      {1.0f, 0.914f, 0.0f}};
    static const float kFill[3][3] = {{0.141f, 0.141f, 0.141f},
                                      {0.2f, 0.2f, 0.2f},
                                      {0.2f, 0.2f, 0.2f}};
    static const float kFrame[3][3] = {{0.4f, 0.4f, 0.4f},
                                       {1.0f, 1.0f, 1.0f},
                                       {1.0f, 0.914f, 0.0f}};
    game::nodeSetColor(p->strip + game::kStripText, kText[look]);
    game::nodeSetColor(p->strip + game::kStripFill, kFill[look]);
    if (frameOn)
    {
        uint8_t* frame = p->strip + game::kStripFrame;
        float thick = look ? 3.0f : 2.0f;
        game::nodeSetColor(frame, kFrame[look]);
        memcpy(frame + game::kFrameThickness, &thick, 4);
        game::frameLayout(frame);
    }
}

// Its nodes must have taken the UI context of the game's slots (the text's font comes from it).
// Without it the panel has no strip and shows every row. Whether a panel gets one is set by the
// collapse setting at its build.
void build(Panel* p, uint64_t want, const char* how)
{
    p->stripBuilt = p->stripOk = p->stripFocus = p->stripHover = 0;
    p->stripLook = -1;
    if (!foldOn || !foldSet)
        return;
    uint8_t* box = p->strip;
    uint8_t* fill = box + game::kStripFill;
    uint8_t* text = box + game::kStripText;
    uint8_t* frame = box + game::kStripFrame;
    memset(box, 0, game::kStripBytes);
    game::nodeInit(box, game::kNodeKindBox);
    game::nodeInit(fill, game::kNodeKindFill);
    game::put32(fill + game::kFillImage, 0xFFFFFFFFu);
    game::textInit(text);
    if (frameOn)
        game::frameInit(frame, game::kLayerCardFrame);
    if (game::get64(box + game::kNodeContext) != want ||
        game::get64(fill + game::kNodeContext) != want ||
        game::get64(text + game::kNodeContext) != want ||
        // (the frame's images are made in the same call)
        (frameOn && game::get64(frame + game::kNodeContext) != want))
    {
        LOG_ONCE(
            logs::kBuild,
            "panel %p (%s): the fold strip got UI context %llx, the game's slots have %llx; no strip, "
            "every row shows",
            static_cast<void*>(p->panel),
            how,
            static_cast<unsigned long long>(game::get64(box + game::kNodeContext)),
            static_cast<unsigned long long>(want));
        return;
    }
    game::nodeSetSize(box, game::vec2(game::kStripWidth, game::kStripHeight));
    game::nodeSetPivot(box, 0);
    game::nodeSetAnchor(box, 0);
    game::nodeSetSize(fill, game::vec2(game::kStripFillWidth, game::kStripFillHeight));
    game::nodeSetPosition(fill, game::vec2(game::kSlotInset, game::kSlotInset));
    game::nodeSetAlpha(fill, 1.0f);
    game::nodeSetLayer(fill, game::kLayerCardFill);
    game::nodeAddChild(box, fill, 0);
    if (frameOn)
    {
        // its lines and its sides' gap before its size, then its layout, as SlotWidget_ApplyState
        // does it
        float thick = 2.0f;
        float gap = game::kStripSideGap;
        memcpy(frame + game::kFrameThickness, &thick, 4);
        memcpy(frame + game::kFrameSideGap, &gap, 4);
        game::nodeSetSize(frame, game::vec2(game::kStripWidth, game::kStripHeight));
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
    game::nodeAddChild(p->panel, box, 0); // placed by panels::placeSlots
    p->stripBuilt = 1;
    p->stripOk = wanted(p);
    p->stripPos = p->stripOk ? 1.0f : 0.0f;
    p->stripTick = 0;
    draw(p);
    LOG_ONCE(logs::kFold,
             "panel %p (%s): fold strip linked, %s%s",
             static_cast<void*>(p->panel),
             how,
             p->folded ? "folded" : "unfolded",
             p->stripOk ? "" : " (not in use at this count)");
}

} // namespace strip
