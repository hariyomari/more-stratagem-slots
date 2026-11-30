// ---- settings in force --------------------------------------------------------------------------
#include "mss_apply.hpp"

#include "mod-kit/hmk_page.hpp"
#include "mss_entry.hpp"
#include "mss_game.hpp"
#include "mss_host.hpp"
#include "mss_menu.hpp"
#include "mss_mi_wheel.hpp"
#include "mss_settings.hpp"
#include "mss_state.hpp"
#include "mss_tick.hpp"

using globals::codeChecked;
using globals::extra;
using globals::foldAnimate;
using globals::foldRows;
using globals::foldSet;
using globals::hfApi;
using globals::hfMod;
using globals::hooked;
using globals::hostLock;
using globals::hostOn;
using globals::hostSlots;
using globals::keyNext;
using globals::keyPrev;
using globals::loadoutCode;
using globals::loadoutHooked;
using globals::own;
using globals::pageAdded;
using globals::pageLock;
using globals::pageRearm;
using globals::ticking;
using globals::wheelInvert;
using globals::wheelOn;

namespace globals
{

// Sets the globals from own and the host's row. Slots, page_lock and page_added, the host's too,
// change only outside a mission and its loading, so the pages play a mission with what they started
// it with. The rest change at any time. The count goes above 4 only if the loadout screen's code is
// known, and its hooks go in the first time it does.
int ticking;     // entry::gameTick is registered
int codeChecked; // entry::gameLoaded checked the game's code

} // namespace globals

namespace settings
{

int isInGame()
{
    uint32_t state = hfApi->game_state(hfMod);
    return state == HF_STATE_MISSION || state == HF_STATE_PREPARE_MISSION;
}

void enforce(int start)
{
    const Settings* s = &own;
    keyPrev = s->keyPrev;
    keyNext = s->keyNext;
    wheelInvert = s->wheelInvert;
    foldSet = s->collapse;
    foldRows = s->collapseRows;
    foldAnimate = s->collapseAnimate;
    if (s->wheel != wheelOn)
    {
        wheelOn = s->wheel;
        // off keeps the thread, entry::gameTick stops taking the wheel
        if (wheelOn && hooked && ticking)
            wheel::start();
    }
    if (!start && s->pageRearm != pageRearm)
        LOG_ONCE(logs::kSettings, "page_rearm %s", s->pageRearm ? "on" : "off");
    pageRearm = s->pageRearm;
    // the rest waits for the mission to end, every sync asks again
    if (!start && isInGame())
        return;

    uint32_t slots = hostOn ? hostSlots : s->slots;
    if (slots > game::kGameSlots && codeChecked && !loadoutCode)
    {
        LOG_ONCE(logs::kSettings,
                 "slots = %u, but the loadout screen's code is not the one this mod knows: 4 slots",
                 slots);
        slots = game::kGameSlots;
    }
    if (slots != globals::slots)
    {
        if (!start)
            LOG_ONCE(logs::kSettings,
                     "slots: %u -> %u (%s); open loadout cards follow",
                     globals::slots,
                     slots,
                     hostOn ? "the host's" : "this machine's");
        globals::slots = slots;
        extra = slots - game::kGameSlots;
    }
    if (extra != 0 && hooked && !loadoutHooked && loadoutCode)
        entry::installLoadoutHooks(hfMod);

    int lock = hostOn ? hostLock : s->pageLock;
    if (!start && (lock != pageLock || s->pageAdded != pageAdded))
        LOG_ONCE(logs::kSettings,
                 "page_lock %s, page_added %s",
                 lock ? "on" : "off",
                 s->pageAdded ? "on" : "off");
    pageLock = lock;
    pageAdded = s->pageAdded;
}

// The count control's change is saved and in force at once, and every open card follows. 1 if it
// changed.
int setCount(uint32_t slots)
{
    if (countLocked() || slots < game::kGameSlots || slots > game::kMaxSlots || slots == own.slots)
        return 0;
    own.slots = slots;
    write();
    enforce(0);
    menu::publish();
    LOG_ONCE(logs::kSettings, "count control: slots = %u (saved)", own.slots);
    return 1;
}

// Runs every game update. Takes the menu's Apply at once and syncs the host's settings every
// host::kSyncEveryMs.
void tick()
{
    static ULONGLONG synced;
    hmk::page::inGame(isInGame() != 0); // the kit's tick has watched the menu's key by now
    Settings asked;
    int apply = menu::take(&asked);
    if (apply)
    {
        clampAll(&asked);
        asked.unused = 0;
        own = asked;
        int saved = write();
        LOG_ONCE(
            logs::kSettings,
            "settings menu: applied%s; slots = %u, collapse %s (%u rows), page keys 0x%02X / 0x%02X, "
            "page_wheel %s%s, page_lock %s, page_added %s, page_rearm %s",
            saved ? " and saved" : " (not saved)",
            own.slots,
            own.collapse ? "on" : "off",
            own.collapseRows,
            own.keyPrev,
            own.keyNext,
            own.wheel ? "on" : "off",
            own.wheelInvert ? " (inverted)" : "",
            own.pageLock ? "on" : "off",
            own.pageAdded ? "on" : "off",
            own.pageRearm ? "on" : "off");
    }
    ULONGLONG ms = GetTickCount64();
    if (!apply && ms - synced < host::kSyncEveryMs)
        return;
    synced = ms;
    host::sync();
    enforce(0);
    menu::publish();
}

} // namespace settings
