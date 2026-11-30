/* ---- exports ------------------------------------------------------------------------------------------------------ */
#include "mss_exports.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_panels.hpp"
#include "mss_lo_focus.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_update.hpp"

using globals::inMission;
using globals::pageRequest;
using globals::pager;
using globals::slots;
using globals::started;
using panels::Panel;

namespace globals
{

/* Other mods call these by name, and more_stratagem_slots.h describes them. A new version only adds functions and
 * never changes these. They run on the game thread. */
volatile LONG pageRequest = -1; /* the page mss_set_page asked for, taken by entry::gameTick */
int started;                    /* hellforge_mod_init succeeded, so the exports answer */

} // namespace globals

namespace exports
{

/* The page exports answer only while entry::gameTick works the pages. */
static int pagesLive()
{
    if (!started || !pager.active || !pager.checked || !inMission || pager.pages == 0) return 0;
    const uint8_t* list = pages::localList();
    return list != nullptr && pages::missionList(list);
}

} // namespace exports

extern "C" HF_MOD_EXPORT uint32_t mss_version(void) { return started ? MSS_VERSION : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_slots(void) { return started ? slots : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_get_slots(const void* card, uint32_t* types, uint32_t capacity)
{
    /* a card without extra slots (built at 4, or before the loadout hooks went in) is the game's and isn't read */
    if (!started || card == nullptr || (types == nullptr && capacity != 0)) return 0;
    uint8_t* panel = const_cast<uint8_t*>(static_cast<const uint8_t*>(card)) + game::kCardPanel;
    Panel* p = panels::find(panel);
    if (p == nullptr || !p->built || p->extra == 0) return 0;
    for (uint32_t i = 0; i < panels::slotCount(p) && i < capacity; i++)
    {
        const uint8_t* w = i < game::kGameSlots ? panels::gameSlot(panel, i) : panels::extraWidget(p, i - game::kGameSlots);
        types[i] = focus::isLocked(w) ? MSS_SLOT_LOCKED : game::get32(w + game::kWidgetType);
    }
    return panels::slotCount(p);
}

extern "C" HF_MOD_EXPORT uint32_t mss_page(void) { return exports::pagesLive() ? pager.page : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_page_count(void) { return exports::pagesLive() ? pager.pages : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_picks(MssPick* picks, uint32_t capacity)
{
    if (!exports::pagesLive() || (picks == nullptr && capacity != 0)) return 0;
    uint32_t items = pager.items < pages::kMaxItems ? pager.items : pages::kMaxItems;
    for (uint32_t k = 0; k < items && k < capacity; k++)
    {
        picks[k].type = game::get32(pager.state[k]);
        picks[k].page = pager.perPage != 0 ? k / pager.perPage : 0;
        picks[k].flags = ((pager.shown[k] || pager.held[k]) && !pager.gone[k] ? MSS_PICK_SHOWN : 0) |
                         (pager.gone[k] ? MSS_PICK_USED_UP : 0) | (k >= pager.picks ? MSS_PICK_ADDED : 0);
    }
    return items;
}

extern "C" HF_MOD_EXPORT int mss_set_page(uint32_t page)
{
    if (!exports::pagesLive() || page >= pager.pages) return 0;
    InterlockedExchange(&pageRequest, static_cast<LONG>(page));
    return 1;
}
