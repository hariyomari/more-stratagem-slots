// ---- the game update ----------------------------------------------------------------------------
#include "mss_tick.hpp"

#include "mod-kit/hmk_input.hpp"
#include "mss_apply.hpp"
#include "mss_entry.hpp"
#include "mss_exports.hpp"
#include "mss_game.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_label.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_rearm.hpp"
#include "mss_mi_update.hpp"
#include "mss_mi_wheel.hpp"
#include "mss_state.hpp"

using globals::codeState;
using globals::eaglesOk;
using globals::followOk;
using globals::hfApi;
using globals::hfMod;
using globals::hooked;
using globals::hookTried;
using globals::inMission;
using globals::keyNext;
using globals::keyPrev;
using globals::labelOk;
using globals::listIsOpen;
using globals::listSeen;
using globals::pager;
using globals::pageRequest;
using globals::parkRefit;
using globals::refitting;
using globals::wheelInvert;
using globals::wheelOn;
using globals::wheelSteps;
using globals::wheelUntil;

namespace globals
{

// What entry's gameLoaded found, entry::kCodeOther or kCodeKnown, and 0 until it has ended.
// Interlocked, as HellForge's watch thread sets it and gameTick reads it.
LONG codeState;
int hookTried; // installHooks ran (once)
int hooked;    // the main hooks are in, so gameTick does its work

} // namespace globals

namespace entry
{

// Page keys and the wheel while the list is open. Until the hooks are in it waits for the game to
// reach the ship, where they go in (see installHooks). It runs from the start, so that the settings
// menu's Apply works with a game whose code isn't this mod's.
void gameTick()
{
    // gameLoaded writes what settings::tick reads, so nothing runs before it has ended
    const LONG state = InterlockedCompareExchange(&codeState, 0, 0);
    if (state == 0)
        return;
    settings::tick(); // the menu's Apply and the host's settings, hooks or not
    if (state != kCodeKnown)
        return;
    if (!hooked)
    {
        uint32_t state = hfApi->game_state(hfMod);
        if (!hookTried && state != HF_STATE_NONE && state != HF_STATE_SPLASH &&
            state != HF_STATE_TITLE)
            installHooks(hfMod);
        return;
    }
    static int wasPrev;
    static int wasNext;
    int prev = (GetAsyncKeyState(static_cast<int>(keyPrev)) & 0x8000) != 0;
    int next = (GetAsyncKeyState(static_cast<int>(keyNext)) & 0x8000) != 0;
    int pressPrev = prev && !wasPrev;
    int pressNext = next && !wasNext;
    wasPrev = prev;
    wasNext = next;
    ULONGLONG ms = GetTickCount64();
    // What other mods or the mission added to the list is taken into the pages. If the list is then
    // fuller than a page allows, the page is put in again to free the spare rows for the next
    // addition. page_lock holds that back too.
    int mission = hfApi->game_state(hfMod) == HF_STATE_MISSION;
    InterlockedExchange(&inMission, mission);
    // a list that isn't the mission's yet, or no longer is, gets no refit and no page change
    static int wasOurs = 1;
    const uint8_t* oursList = pager.active && mission ? pages::localList() : nullptr;
    int ours = oursList != nullptr && pages::missionList(oursList);
    if (oursList != nullptr && ours != wasOurs)
    {
        wasOurs = ours;
        if (ours)
            LOG_ONCE(logs::kPage, "pages: the list is the mission's again");
        else
            LOG_ONCE(
                logs::kPage,
                "pages: none of the game's %u entries from ready-up are in the list (%u entries; the "
                "mission is over?): the list is left as it is",
                pager.fixed,
                game::get32(oursList + game::kLoadoutCount));
    }
    if (pager.active && mission && ours)
    {
        const uint8_t* now = pages::localList();
        uint32_t n = now != nullptr ? game::get32(now + game::kLoadoutCount) : 0;
        if (now != nullptr && !pager.checked && n >= pager.inRecord && n <= game::kGameListMax)
        {
            // the pages' record must be this player's, so its picks have to be in the local list
            uint8_t taken[game::kGameListMax] = {0};
            uint32_t seen = 0;
            for (uint32_t k = 0; k < pager.inRecord; k++)
            {
                uint32_t type = game::get32(pager.state[k]);
                uint32_t i = 0;
                while (i < n && (taken[i] || pages::entryType(now, i) != type))
                    i++;
                if (i < n)
                {
                    taken[i] = 1;
                    seen++;
                }
            }
            pager.checked = 1;
            if (seen < pager.inRecord)
            {
                LOG_ONCE(
                    logs::kPage,
                    "pages: only %u of the record's %u picks are in the local list (another player's "
                    "record?): no pages this mission",
                    seen,
                    pager.inRecord);
                pager.active = 0;
            }
        }
        if (now != nullptr && pager.active && pager.checked && eaglesOk)
            rearm::tick();
        if (now != nullptr && pager.active && pager.checked && followOk)
            hand::follow(ms);
        if (now != nullptr && pager.active && pager.checked && pages::fit(now) > pager.perPage)
        {
            refitting = 1;
            pages::switchTo(pager.page, "room in the list", 0);
            refitting = 0;
        }
        // A parked entry the game would show now goes in the list, and one it wouldn't goes out
        // (see "parking"), by putting the same page in again. Held back like any change of rows,
        // then tried again.
        static ULONGLONG parkTried;
        if (now != nullptr && pager.active && pager.checked && parking::pending() &&
            ms - parkTried >= game::kParkEveryMs)
        {
            parkTried = ms;
            refitting = parkRefit = 1;
            pages::switchTo(pager.page, "a parked stratagem", 0);
            refitting = parkRefit = 0;
        }
        // a page another mod asked for (mss_set_page), handled like a page key
        LONG asked = InterlockedExchange(&pageRequest, -1);
        if (asked >= 0 && now != nullptr && pager.active && pager.checked &&
            static_cast<uint32_t>(asked) < pager.pages &&
            static_cast<uint32_t>(asked) != pager.page &&
            pages::switchTo(static_cast<uint32_t>(asked), "another mod", 0) > 0)
            game::playSound(0, game::kSoundMove);
    }
    else
        // no pages, so an old request doesn't wait for the next mission
        InterlockedExchange(&pageRequest, -1);
    int live = pager.active && (!mission || ours) && pager.pages >= 2 && listIsOpen &&
               (!labelOk || ms - static_cast<ULONGLONG>(listSeen) < wheel::kWheelLiveMs) &&
               hmk::input::gameFocused();
    // page_wheel turned off after the thread started, so the hook takes no wheel and old steps are
    // dropped
    InterlockedExchange64(&wheelUntil,
                          live && wheelOn ? static_cast<LONG64>(ms + wheel::kWheelLiveMs) : 0);
    LONG wheel = InterlockedExchange(&wheelSteps, 0);
    if (!wheelOn)
        wheel = 0;
    if (!live)
        return;
    // one step per update
    int step = pressNext ? 1 : pressPrev ? -1 : wheel > 0 ? 1 : wheel < 0 ? -1 : 0;
    if (step == 0)
        return;
    if (!pressNext && !pressPrev && (wheel > 1 || wheel < -1))
        InterlockedExchangeAdd(&wheelSteps, wheel - step); // the rest for the next updates
    const char* why = pressNext                          ? "next key"
                      : pressPrev                        ? "previous key"
                      : (step > 0) != (wheelInvert != 0) ? "wheel up"
                                                         : "wheel down";
    uint32_t to =
        step > 0 ? (pager.page + 1) % pager.pages : (pager.page + pager.pages - 1) % pager.pages;
    if (pages::switchTo(to, why, 0) > 0)
        game::playSound(0, game::kSoundMove);
    else
        InterlockedExchange(&wheelSteps, 0); // held back, so drop the wheel's other steps
}

} // namespace entry
