/* ---- exports ------------------------------------------------------------------------------------------------------ */

/* Functions other code mods call by name (more_stratagem_slots.h, where they are described). Their names and what they
 * do never change: a new version only adds functions. They run on the game thread, as this mod's own work does. */
static volatile LONG g_page_request = -1; /* mss_set_page: the page asked for, taken by Tick */
static int g_started;                     /* hellforge_mod_init succeeded: the exports answer */

/* The pages answer only as Tick works on them: during a mission, for the local player's picks (checked in the local
 * list), while the list is still the mission's */
static int PagesLive(void)
{
    if (!g_started || !g_pager.active || !g_pager.checked || !g_in_mission || g_pager.pages == 0) return 0;
    const uint8_t* list = LocalList();
    return list != NULL && MissionList(list);
}

extern "C" HF_MOD_EXPORT uint32_t mss_version(void) { return g_started ? MSS_VERSION : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_slots(void) { return g_started ? g_slots : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_get_slots(const void* card, uint32_t* types, uint32_t capacity)
{
    /* a card with no extra slots (built with slots = 4, or before the loadout hooks went in) is the game's: not read */
    if (!g_started || card == NULL || (types == NULL && capacity != 0)) return 0;
    uint8_t* panel = (uint8_t*)card + CARD_PANEL;
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built || p->extra == 0) return 0;
    for (uint32_t i = 0; i < PanelSlots(p) && i < capacity; i++)
    {
        const uint8_t* w = i < GAME_SLOTS ? GameSlot(panel, i) : Extra(p, i - GAME_SLOTS);
        types[i] = Locked(w) ? MSS_SLOT_LOCKED : Get32(w + WIDGET_TYPE);
    }
    return PanelSlots(p);
}

extern "C" HF_MOD_EXPORT uint32_t mss_page(void) { return PagesLive() ? g_pager.page : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_page_count(void) { return PagesLive() ? g_pager.pages : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_picks(MssPick* picks, uint32_t capacity)
{
    if (!PagesLive() || (picks == NULL && capacity != 0)) return 0;
    uint32_t items = g_pager.items < MAX_ITEMS ? g_pager.items : MAX_ITEMS;
    for (uint32_t k = 0; k < items && k < capacity; k++)
    {
        picks[k].type = Get32(g_pager.state[k]);
        picks[k].page = g_pager.per_page != 0 ? k / g_pager.per_page : 0;
        picks[k].flags = ((g_pager.shown[k] || g_pager.held[k]) && !g_pager.gone[k] ? MSS_PICK_SHOWN : 0) |
                         (g_pager.gone[k] ? MSS_PICK_USED_UP : 0) | (k >= g_pager.picks ? MSS_PICK_ADDED : 0);
    }
    return items;
}

extern "C" HF_MOD_EXPORT int mss_set_page(uint32_t page)
{
    if (!PagesLive() || page >= g_pager.pages) return 0;
    InterlockedExchange(&g_page_request, (LONG)page);
    return 1;
}

