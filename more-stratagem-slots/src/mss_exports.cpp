/* ---- exports ------------------------------------------------------------------------------------------------------ */
#include "mss_exports.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_panels.hpp"
#include "mss_lo_focus.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_update.hpp"

namespace mss
{

/* Other mods call these by name, and more_stratagem_slots.h describes them. A new version only adds functions and
 * never changes these. They run on the game thread. */
volatile LONG g_pageRequest = -1; /* the page mss_set_page asked for, taken by gameTick */
int g_started;                    /* hellforge_mod_init succeeded, so the exports answer */

/* The page exports answer only while gameTick works the pages. */
static int pagesLive()
{
    if (!g_started || !g_pager.active || !g_pager.checked || !g_inMission || g_pager.pages == 0) return 0;
    const uint8_t* list = localList();
    return list != nullptr && missionList(list);
}

extern "C" HF_MOD_EXPORT uint32_t mss_version(void) { return g_started ? MSS_VERSION : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_slots(void) { return g_started ? g_slots : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_get_slots(const void* card, uint32_t* types, uint32_t capacity)
{
    /* a card without extra slots (built at 4, or before the loadout hooks went in) is the game's and isn't read */
    if (!g_started || card == nullptr || (types == nullptr && capacity != 0)) return 0;
    uint8_t* panel = const_cast<uint8_t*>(static_cast<const uint8_t*>(card)) + kCardPanel;
    Panel* p = findPanel(panel);
    if (p == nullptr || !p->built || p->extra == 0) return 0;
    for (uint32_t i = 0; i < panelSlots(p) && i < capacity; i++)
    {
        const uint8_t* w = i < kGameSlots ? gameSlot(panel, i) : extraWidget(p, i - kGameSlots);
        types[i] = isLocked(w) ? MSS_SLOT_LOCKED : get32(w + kWidgetType);
    }
    return panelSlots(p);
}

extern "C" HF_MOD_EXPORT uint32_t mss_page(void) { return pagesLive() ? g_pager.page : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_page_count(void) { return pagesLive() ? g_pager.pages : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_picks(MssPick* picks, uint32_t capacity)
{
    if (!pagesLive() || (picks == nullptr && capacity != 0)) return 0;
    uint32_t items = g_pager.items < kMaxItems ? g_pager.items : kMaxItems;
    for (uint32_t k = 0; k < items && k < capacity; k++)
    {
        picks[k].type = get32(g_pager.state[k]);
        picks[k].page = g_pager.perPage != 0 ? k / g_pager.perPage : 0;
        picks[k].flags = ((g_pager.shown[k] || g_pager.held[k]) && !g_pager.gone[k] ? MSS_PICK_SHOWN : 0) |
                         (g_pager.gone[k] ? MSS_PICK_USED_UP : 0) | (k >= g_pager.picks ? MSS_PICK_ADDED : 0);
    }
    return items;
}

extern "C" HF_MOD_EXPORT int mss_set_page(uint32_t page)
{
    if (!pagesLive() || page >= g_pager.pages) return 0;
    InterlockedExchange(&g_pageRequest, static_cast<LONG>(page));
    return 1;
}

} // namespace mss
