// ---- the extra widgets --------------------------------------------------------------------------
#include "mss_lo_panels.hpp"

#include "mss_game.hpp"
#include "mss_state.hpp"

using globals::evictNext;
using globals::panelCount;
using globals::panelTable;

namespace panels
{

Panel* find(const uint8_t* panel)
{
    for (uint32_t i = 0; i < panelCount; i++)
        if (panelTable[i].panel == panel)
            return &panelTable[i];
    return nullptr;
}

// A full table reuses its oldest entry. That entry's widgets stay allocated, as a panel that still
// exists may point at them. Every entry has room for game::kMaxExtra widgets (about 75 KB), so a
// panel that comes back at the same address is built again in the same memory whatever the count is
// then.
Panel* add(uint8_t* panel)
{
    Panel* p = find(panel);
    if (p != nullptr)
        return p;
    uint8_t* widgets = static_cast<uint8_t*>(
        VirtualAlloc(nullptr,
                     static_cast<size_t>(game::kMaxExtra) * game::kWidgetSize + game::kStripBytes +
                         game::kCtlBytes,
                     MEM_COMMIT | MEM_RESERVE,
                     PAGE_READWRITE));
    if (widgets == nullptr)
    {
        LOG_ONCE(logs::kBuild,
                 "could not allocate the extra slot widgets (error %lu)",
                 GetLastError());
        return nullptr;
    }
    if (panelCount < game::kMaxPanels)
        p = &panelTable[panelCount++];
    else
    {
        p = &panelTable[evictNext];
        evictNext = (evictNext + 1) % game::kMaxPanels;
        LOG_ONCE(logs::kBuild,
                 "panel table full: panel %p's entry goes to %p",
                 static_cast<void*>(p->panel),
                 static_cast<void*>(panel));
    }
    p->panel = panel;
    p->widgets = widgets;
    p->strip = widgets + static_cast<size_t>(game::kMaxExtra) * game::kWidgetSize;
    p->ctl = p->strip + game::kStripBytes;
    p->extra = p->rows = p->buildExtra = 0;
    p->built = 0;
    p->failed = 0;
    p->focus = p->hover = p->pickRow = -1;
    p->stripBuilt = p->stripOk = p->stripFocus = p->stripHover = 0;
    p->stripPos = 0.0f;
    p->stripTick = 0;
    p->ctlOk = p->ctlShown = p->synced = 0;
    p->ctlHover = -1;
    p->stripColumn = 0;
    p->stripLook = -1;
    p->foldPos = 1.0f;
    p->foldTick = 0;
    p->remoteSeen = 0xFFFFFFFFu;
    return p;
}

} // namespace panels
