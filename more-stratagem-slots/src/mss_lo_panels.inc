/* ---- the extra widgets ------------------------------------------------------------------------------------------- */

static Panel* FindPanel(const uint8_t* panel)
{
    for (uint32_t i = 0; i < g_panel_count; i++)
        if (g_panels[i].panel == panel) return &g_panels[i];
    return NULL;
}

/* A table entry for the panel. When the table is full the oldest entry is reused; its widgets stay allocated (a panel
 * that still exists may point at them). Each entry has room for MAX_EXTRA widgets (about 75 KB), whatever the count:
 * a panel that comes back at the same address is built again in the same memory, with the count of that time. */
static Panel* AddPanel(uint8_t* panel)
{
    Panel* p = FindPanel(panel);
    if (p != NULL) return p;
    uint8_t* widgets = (uint8_t*)VirtualAlloc(NULL, (size_t)MAX_EXTRA * WIDGET_SIZE + STRIP_BYTES + CTL_BYTES,
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (widgets == NULL)
    {
        LOG_ONCE(LOG_BUILD, "could not allocate the extra slot widgets (error %lu)", GetLastError());
        return NULL;
    }
    if (g_panel_count < MAX_PANELS) p = &g_panels[g_panel_count++];
    else
    {
        p = &g_panels[g_evict_next];
        g_evict_next = (g_evict_next + 1) % MAX_PANELS;
        LOG_ONCE(LOG_BUILD, "panel table full: panel %p's entry goes to %p", (void*)p->panel, (void*)panel);
    }
    p->panel = panel;
    p->widgets = widgets;
    p->strip = widgets + (size_t)MAX_EXTRA * WIDGET_SIZE;
    p->ctl = p->strip + STRIP_BYTES;
    p->extra = p->rows = p->build_extra = 0;
    p->built = 0;
    p->failed = 0;
    p->focus = p->hover = p->pick_row = -1;
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->strip_pos = 0.0f;
    p->strip_tick = 0;
    p->ctl_ok = p->ctl_shown = p->synced = 0;
    p->ctl_hover = -1;
    p->strip_column = 0;
    p->strip_look = -1;
    p->fold_pos = 1.0f;
    p->fold_tick = 0;
    p->remote_seen = 0xFFFFFFFFu;
    return p;
}

