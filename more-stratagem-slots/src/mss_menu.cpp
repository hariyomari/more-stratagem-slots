/* ---- the settings menu ------------------------------------------------------------------------------------------- */
#include "mss_menu.hpp"
#include "mss_settings.hpp"
#include "mss_host.hpp"
#include "mod-kit/hmk_input.hpp"
#include "mod-kit/hmk_page.hpp"

namespace mss
{

/* The menu is the kit's settings page (hmk::page), a screen over the game (add_screen, SDK 17) with a row for every
 * setting in kSchema and Apply. The kit draws it on HellForge's render thread and watches menu_key on the game thread.
 * Apply hands the page's draft to gameTick (menuTake), and gameTick saves it, applies it and shows the result back
 * (menuPublish). */
static const hmk::page::Spec kPage = {
    &kSchema, "more stratagem slots", "More Stratagem Slots settings",
    "your settings file from before 0.4.0 is still in your hellforge mods folder (more-stratagem-slots.ini). its "
    "settings are copied over these each time the game starts, so anything you change here reverts when you restart. "
    "close the game and delete that file to keep your changes."
};

/* gameTick calls this to refresh what the menu shows and the key that opens it. While joined, the rows of slots and
 * page_lock show the host's. */
void menuPublish()
{
    Settings host = g_own;
    host.slots = g_hostSlots;
    host.pageLock = g_hostLock != 0;
    hmk::page::hotkey(g_own.menuKey, g_own.menuMods);
    hmk::page::publish(&g_own, &host, { g_hostOn != 0, g_role == HF_SESSION_HOST, g_oldFile != 0 });
}

/* gameTick calls this. 1 when Apply was pressed, with the draft in *out. */
int menuTake(Settings* out) { return hmk::page::take(out); }

void addMenu(const HfApi* api, HfMod* mod)
{
    if (!hmk::page::add(kPage)) return; /* the kit's log says why */
    char name[48];
    hmk::comboName(g_own.menuKey, g_own.menuMods, name, sizeof name);
    api->log(mod, "settings menu: %s opens and closes it", name);
}

} // namespace mss
