/* ---- the game update --------------------------------------------------------------------------------------------- */
#include "mss_tick.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_rearm.hpp"
#include "mss_mi_label.hpp"
#include "mss_mi_wheel.hpp"
#include "mss_mi_update.hpp"
#include "mss_exports.hpp"
#include "mss_apply.hpp"
#include "mss_entry.hpp"
#include "mod-kit/hmk_input.hpp"

namespace mss
{

int g_hookTried; /* installHooks ran (once) */
int g_hooked;    /* the main hooks are in, so gameTick does its work */

/* Page keys and the wheel while the list is open. Until the hooks are in it waits for the game to reach the ship, where
 * they go in (see installHooks). */
void gameTick()
{
    settingsTick(); /* the menu's Apply and the host's settings, hooks or not */
    if (!g_hooked)
    {
        uint32_t state = hf->game_state(self);
        if (!g_hookTried && state != HF_STATE_NONE && state != HF_STATE_SPLASH && state != HF_STATE_TITLE)
            installHooks(self);
        return;
    }
    static int wasPrev, wasNext;
    int prev = (GetAsyncKeyState(static_cast<int>(g_keyPrev)) & 0x8000) != 0,
        next = (GetAsyncKeyState(static_cast<int>(g_keyNext)) & 0x8000) != 0;
    int pressPrev = prev && !wasPrev, pressNext = next && !wasNext;
    wasPrev = prev;
    wasNext = next;
    ULONGLONG ms = GetTickCount64();
    /* What other mods or the mission added to the list is taken into the pages. If the list is then fuller than a page
     * allows, the page is put in again to free the spare rows for the next addition. page_lock holds that back too. */
    int mission = hf->game_state(self) == HF_STATE_MISSION;
    InterlockedExchange(&g_inMission, mission);
    /* a list that isn't the mission's yet, or no longer is, gets no refit and no page change */
    static int wasOurs = 1;
    const uint8_t* oursList = g_pager.active && mission ? localList() : nullptr;
    int ours = oursList != nullptr && missionList(oursList);
    if (oursList != nullptr && ours != wasOurs)
    {
        wasOurs = ours;
        if (ours) LOG_ONCE(kLogPage, "pages: the list is the mission's again");
        else
            LOG_ONCE(kLogPage, "pages: none of the game's %u entries from ready-up are in the list (%u entries; the "
                     "mission is over?): the list is left as it is", g_pager.fixed, get32(oursList + kLoadoutCount));
    }
    if (g_pager.active && mission && ours)
    {
        const uint8_t* now = localList();
        uint32_t n = now != nullptr ? get32(now + kLoadoutCount) : 0;
        if (now != nullptr && !g_pager.checked && n >= g_pager.inRecord && n <= kGameListMax)
        {
            /* the pages' record must be this player's, so its picks have to be in the local list */
            uint8_t taken[kGameListMax] = { 0 };
            uint32_t seen = 0;
            for (uint32_t k = 0; k < g_pager.inRecord; k++)
            {
                uint32_t type = get32(g_pager.state[k]), i = 0;
                while (i < n && (taken[i] || entryType(now, i) != type)) i++;
                if (i < n) { taken[i] = 1; seen++; }
            }
            g_pager.checked = 1;
            if (seen < g_pager.inRecord)
            {
                LOG_ONCE(kLogPage, "pages: only %u of the record's %u picks are in the local list (another player's "
                         "record?): no pages this mission", seen, g_pager.inRecord);
                g_pager.active = 0;
            }
        }
        if (now != nullptr && g_pager.active && g_pager.checked && g_eaglesOk) rearmTick();
        if (now != nullptr && g_pager.active && g_pager.checked && g_followOk) followHand(ms);
        if (now != nullptr && g_pager.active && g_pager.checked && fitPages(now) > g_pager.perPage)
        {
            g_refitting = 1;
            switchPage(g_pager.page, "room in the list", 0);
            g_refitting = 0;
        }
        /* A parked entry the game would show now goes in the list, and one it wouldn't goes out (see "parking"), by
         * putting the same page in again. Held back like any change of rows, then tried again. */
        static ULONGLONG parkTried;
        if (now != nullptr && g_pager.active && g_pager.checked && parkPending() && ms - parkTried >= kParkEveryMs)
        {
            parkTried = ms;
            g_refitting = g_parkRefit = 1;
            switchPage(g_pager.page, "a parked stratagem", 0);
            g_refitting = g_parkRefit = 0;
        }
        /* a page another mod asked for (mss_set_page), handled like a page key */
        LONG asked = InterlockedExchange(&g_pageRequest, -1);
        if (asked >= 0 && now != nullptr && g_pager.active && g_pager.checked &&
            static_cast<uint32_t>(asked) < g_pager.pages && static_cast<uint32_t>(asked) != g_pager.page &&
            switchPage(static_cast<uint32_t>(asked), "another mod", 0) > 0)
            playSound(0, kSoundMove);
    }
    else
        InterlockedExchange(&g_pageRequest, -1); /* no pages, so an old request doesn't wait for the next mission */
    int live = g_pager.active && (!mission || ours) && g_pager.pages >= 2 && g_listIsOpen &&
               (!g_labelOk || ms - static_cast<ULONGLONG>(g_listSeen) < kWheelLiveMs) && hmk::gameFocused();
    /* page_wheel turned off after the thread started, so the hook takes no wheel and old steps are dropped */
    InterlockedExchange64(&g_wheelUntil, live && g_wheelOn ? static_cast<LONG64>(ms + kWheelLiveMs) : 0);
    LONG wheel = InterlockedExchange(&g_wheelSteps, 0);
    if (!g_wheelOn) wheel = 0;
    if (!live) return;
    int step = pressNext ? 1 : pressPrev ? -1 : wheel > 0 ? 1 : wheel < 0 ? -1 : 0; /* one step per update */
    if (step == 0) return;
    if (!pressNext && !pressPrev && (wheel > 1 || wheel < -1))
        InterlockedExchangeAdd(&g_wheelSteps, wheel - step); /* the rest for the next updates */
    const char* why = pressNext ? "next key" : pressPrev ? "previous key" :
                      (step > 0) != (g_wheelInvert != 0) ? "wheel up" : "wheel down";
    uint32_t to = step > 0 ? (g_pager.page + 1) % g_pager.pages : (g_pager.page + g_pager.pages - 1) % g_pager.pages;
    if (switchPage(to, why, 0) > 0) playSound(0, kSoundMove);
    else InterlockedExchange(&g_wheelSteps, 0); /* held back, so drop the wheel's other steps */
}

} // namespace mss
