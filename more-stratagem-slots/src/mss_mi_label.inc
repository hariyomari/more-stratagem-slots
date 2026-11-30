/* ---- the page label ---------------------------------------------------------------------------------------------- */

/* "page/pages" at the top right of the in-mission list, while it is open and the picks are in pages. A text node of
 * the game's own kind, made the way a row makes its name (same font, colour, alpha and layer) and given its text the
 * way the row update gives a name, as a child of the list's first row: anchored and pivoted at the top right, so it
 * sits on the row's top right corner, LABEL_Y above it. All of it happens in the list's own update, on its thread.
 * The UI's y grows upwards. */
#define LABEL_X 0.0f
#define LABEL_Y 26.0f
#define LABEL_ALPHA 0.7f          /* the row names' (0x1835FEB) */
#define LABEL_LISTS 8u

typedef struct { uint8_t* list; uint8_t* node; int logged; } Label;
static Label g_labels[LABEL_LISTS];
static uint32_t g_label_next;
static int g_label_ok;            /* the label's code matched and its hook is in */

static int Linked(const uint8_t* parent, const uint8_t* node)
{
    const uint8_t* child = *(uint8_t* const*)(parent + NODE_FIRST_CHILD);
    for (uint32_t steps = 0; child != NULL && steps < 256; steps++, child = *(uint8_t* const*)(child + NODE_NEXT))
        if (child == node) return 1;
    return 0;
}

static Label* FindLabel(const uint8_t* list)
{
    for (uint32_t i = 0; i < LABEL_LISTS; i++)
        if (g_labels[i].list == list) return &g_labels[i];
    return NULL;
}

/* The label of this list, made (again) when it is not in the first row's children: the first time, and after the list
 * is built again (a row's init empties its children). A list at a new address gets a new node, and an old node is
 * never freed or reused for another list: an old list still alive may still have it in its children. */
static uint8_t* LabelOf(uint8_t* list)
{
    uint8_t* row0 = list + HUD_ROW0;
    if (*(uint8_t* const*)(row0 + NODE_CONTEXT) == NULL) return NULL;
    Label* l = FindLabel(list);
    if (l == NULL)
    {
        uint8_t* node = (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, TEXT_NODE_SIZE);
        if (node == NULL) return NULL;
        l = &g_labels[g_label_next++ % LABEL_LISTS];
        l->list = list;
        l->node = node;
        l->logged = 0;
    }
    uint8_t* node = l->node;
    if (*(uint8_t* const*)(node + NODE_PARENT) == row0 && Linked(row0, node)) return node;

    static const float kColor[3] = { 1.0f, 0.984f, 0.847f }; /* the row names' (0x21E2D20, y z w) */
    memset(node, 0, TEXT_NODE_SIZE);
    text_init(node);
    memcpy(node + NODE_CONTEXT, row0 + NODE_CONTEXT, 8); /* the font comes from the context: the list's */
    text_font(node, TEXT_STYLE_ROW, 1, 1, 1.0f, 0);
    node_set_position(node, Vec2(LABEL_X, LABEL_Y));
    node_set_pivot(node, Vec2(1.0f, 1.0f));
    node_set_anchor(node, Vec2(1.0f, 1.0f));
    node_set_alpha(node, LABEL_ALPHA);
    node_set_color(node, kColor);
    node_set_layer(node, LAYER_ROW_TEXT);
    node_set_visible(node, 0);
    node_add_child(row0, node, 0);
    l->logged = 0;
    LOG_ONCE(LOG_LABEL, "page label made: list %p, first row %p, node %p, context %p", (void*)list, (void*)row0,
             (void*)node, *(void* const*)(row0 + NODE_CONTEXT));
    return node;
}

static void LabelText(uint8_t* node, const char* text)
{
    char* now = (char*)node + TEXT_BUFFER;
    if (strcmp(now, text) == 0) return;
    lstrcpynA(now, text, TEXT_MAX);
    uint64_t cache = Get64(node + TEXT_CACHE);
    if (cache != 0)
    {
        text_release(0, cache);
        memset(node + TEXT_CACHE, 0, 8);
    }
    text_changed(node);
    node_layout(node);
}

/* For the test of a call-in across a page change: for some seconds after a change, each HUD row's entry index, type,
 * state (3: being called in or flashing after), flash time and call-in time left, logged when its type or state
 * changes. */
#define ROW_STRIDE 14176u
#define ROW_INDEX 14152u          /* u32: the list entry it shows */
#define ROW_TYPE 14156u
#define ROW_STATE 14168u
#define ROW_FLASH 14084u          /* float seconds */
#define ROW_CALL_LEFT 14104u      /* float seconds */
#define HUD_ROWS 16u

static void LogRows(const uint8_t* list)
{
    static uint32_t last[HUD_ROWS][2];
    static uint64_t window;
    uint64_t now = Now();
    if (now == 0 || now >= g_view_until) return;
    int first = window != g_view_until; /* the first frame after a change: every row of the list */
    window = g_view_until;
    const uint8_t* local = LocalList();
    uint32_t count = local != NULL ? Get32(local + LOADOUT_COUNT) : HUD_ROWS;
    if (first)
    {
        const uint8_t* record;
        int armed = ArmedRow(&record);
        LOG_ONCE(LOG_ROWS, "HUD after the change: in-hand record's row %d (type %u), list +227100 %d, +227104 %d", armed + 1,
                 record != NULL ? Get32(record + ARMED_TYPE) : 0, (int)Get32(list + 227100u), (int)Get32(list + 227104u));
    }
    for (uint32_t r = 0; r < HUD_ROWS && r < count; r++)
    {
        const uint8_t* row = list + HUD_ROW0 + r * ROW_STRIDE;
        uint32_t type = Get32(row + ROW_TYPE), state = Get32(row + ROW_STATE);
        float flash, left;
        memcpy(&flash, row + ROW_FLASH, 4);
        memcpy(&left, row + ROW_CALL_LEFT, 4);
        int changed = last[r][0] != type || last[r][1] != state;
        last[r][0] = type;
        last[r][1] = state;
        if (!first && !changed) continue;
        LOG_ONCE(LOG_ROWS, "HUD row %u: entry %u, type %u, state %u, flash %d ms, call-in left %d ms (page %u)", r + 1,
                 Get32(row + ROW_INDEX) + 1, type, state, (int)(flash * 1000.0f), (int)(left * 1000.0f),
                 g_pager.page + 1);
    }
}

/* Asks the game about each parked entry, the way it asks about the list's own for the HUD rows, and from the same
 * place (the HUD list's update): a copy of the local list that holds the parked entries instead. The game update
 * (Tick) then puts them in the list or takes them out. Only while the list's update has someone to show, as the game's
 * own rows are only then (it compares its third argument with a global first, 0x1834A1E: cmp r8d, [rip + ...]). */
static void ParkAsk(uint32_t shown)
{
    static ULONGLONG last;
    static uint8_t copy[LOADOUT_SIZE];
    uint32_t parks = g_pager.parks;
    if (!g_park_ok || !g_pager.active || parks == 0 || parks > GAME_LIST_MAX || !g_in_mission) return;
    const uint8_t* cmp = (const uint8_t*)(game + RVA_LIST_UPDATE + 14);
    int32_t disp;
    memcpy(&disp, cmp + 3, 4);
    if (shown == Get32(cmp + 7 + disp)) return;
    ULONGLONG ms = GetTickCount64();
    if (ms - last < PARK_EVERY_MS) return;
    last = ms;
    const uint8_t* list = LocalList();
    const uint8_t* stratagems = *(const uint8_t* const*)(game + RVA_G_STRATAGEMS);
    if (list == NULL || stratagems == NULL) return;
    memcpy(copy, list, LOADOUT_SIZE);
    memset(copy + LOADOUT_SLOTS, 0, GAME_LIST_MAX * LOADOUT_SLOT);
    for (uint32_t c = 0; c < parks; c++) memcpy(copy + LOADOUT_SLOTS + c * LOADOUT_SLOT, g_pager.park_state[c], 8);
    Put32(copy + LOADOUT_COUNT, parks);
    for (uint32_t c = 0; c < parks; c++)
        if (!g_pager.park_gone[c] && Get32(copy + LOADOUT_SLOTS + c * LOADOUT_SLOT) != 0)
            g_pager.park_want[c] = g_available(stratagems, copy, c) != 0;
}

/* What a HUD row keeps of the entry it showed before, after a change of the list:
 *   its flash (row + ROW_FLASH): "being called in" held for 1.5 s after the entry's call-in ended. While it is above 0,
 *     HudStratagemRow_Update keeps the row's state and only counts it down, whatever entry the row shows by then. A
 *     row that had no entry also starts one, for an entry called in at any time before (seen in game, 0.2.0);
 *   its linger (row + ROW_LINGER): the row stays shown with the list closed for 2 or 3 s after its state changed from
 *     "on cooldown" to "ready", or from "in hand" or "being called in" to another. An entry on cooldown replaced by
 *     one that is ready looks like that change: the new entry showed by itself, with its code, after the list closed.
 * The rows that show another entry lose both, before and after the list's update: every list that updates within
 * FLASH_LIVE_MS of the change (so not only the first one to come by, and for the updates the states settle in). */
#define ROW_LINGER 14080u         /* float seconds */
static void SettleRows(uint8_t* list)
{
    LONG rows = g_flash_rows;
    if (rows == 0 || list == NULL) return;
    if (GetTickCount64() > (ULONGLONG)g_flash_until)
    {
        InterlockedAnd(&g_flash_rows, ~rows);
        return;
    }
    for (uint32_t r = 0; r < HUD_ROWS; r++)
    {
        uint8_t* row = list + HUD_ROW0 + r * ROW_STRIDE;
        uint32_t entry = Get32(row + ROW_INDEX);
        float flash, linger;
        memcpy(&flash, row + ROW_FLASH, 4);
        memcpy(&linger, row + ROW_LINGER, 4);
        if (entry >= GAME_LIST_MAX || ((rows >> entry) & 1) == 0) continue;
        if (flash > 0.0f)
        {
            LOG_ONCE(LOG_HUD, "HUD row %u (entry %u, state %u): its flash of %d ms cleared after the change", r + 1,
                     entry + 1, Get32(row + ROW_STATE), (int)(flash * 1000.0f));
            memset(row + ROW_FLASH, 0, 4);
        }
        if (linger > 0.0f)
        {
            LOG_ONCE(LOG_HUD, "HUD row %u (entry %u, state %u): its linger of %d ms cleared after the change", r + 1,
                     entry + 1, Get32(row + ROW_STATE), (int)(linger * 1000.0f));
            memset(row + ROW_LINGER, 0, 4);
        }
    }
}

static void ListUpdate(uint8_t* list, float a, uint32_t b, float c)
{
    SettleRows(list);
    g_list_update(list, a, b, c);
    SettleRows(list);
    ParkAsk(b);
    if (list != NULL && list[HUD_LIST_OPEN] != 0) InterlockedExchange64(&g_list_seen, (LONG64)GetTickCount64());
    if (list != NULL && g_pager.active) LogRows(list);
    if (list == NULL || !g_label_ok) return;
    int show = g_pager.active && g_pager.pages >= 2 && list[HUD_LIST_OPEN] != 0;
    if (!show)
    {
        Label* l = FindLabel(list);
        if (l != NULL && Get64(l->node + NODE_PARENT) == (uint64_t)(uintptr_t)(list + HUD_ROW0))
            node_set_visible(l->node, 0);
        return;
    }
    uint8_t* node = LabelOf(list);
    if (node == NULL) return;
    char text[24];
    wsprintfA(text, "%u/%u", g_pager.page + 1, g_pager.pages);
    LabelText(node, text);
    node_set_visible(node, 1);
    Label* l = FindLabel(list);
    if (l != NULL && l->logged < 2)
    {
        /* the second frame too: the size comes from the layout */
        l->logged++;
        float size[2], row[2];
        memcpy(size, node + NODE_SIZE_X, 8);
        memcpy(row, list + HUD_ROW0 + NODE_SIZE_X, 8);
        LOG_ONCE(LOG_LABEL, "page label shows \"%s\": its size %d x %d, the first row's %d x %d", text, (int)size[0],
                 (int)size[1], (int)row[0], (int)row[1]);
    }
}

static int GameFocused(void)
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    if (window != NULL) GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

