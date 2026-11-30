// ---- the settings menu --------------------------------------------------------------------------
#include "mss_menu.hpp"

#include "mod-kit/hmk_input.hpp"
#include "mod-kit/hmk_page.hpp"
#include "mss_host.hpp"
#include "mss_settings.hpp"

using globals::hostLock;
using globals::hostOn;
using globals::hostSlots;
using globals::oldFile;
using globals::own;
using globals::role;
using settings::Settings;

namespace
{

// The menu is the kit's settings page (hmk::page), a screen over the game (add_screen, SDK 17) with
// a row for every setting in settings::kSchema and Apply. The kit draws it on HellForge's render
// thread and watches menu_key on the game thread. Apply hands the page's draft to entry::gameTick
// (take), and entry::gameTick saves it, applies it and shows the result back (publish).
const hmk::page::Spec kPage = {
    .schema = &settings::kSchema,
    .title = "more stratagem slots",
    .screenName = "More Stratagem Slots settings",
    .legacyNote =
        "your settings file from before 0.4.0 is still in your hellforge mods folder (more-stratagem-slots.ini). its "
        "settings are copied over these each time the game starts, so anything you change here reverts when you restart. "
        "close the game and delete that file to keep your changes.",
};

} // namespace

namespace menu
{

// entry::gameTick calls this to refresh what the menu shows and the key that opens it. While
// joined, the rows of slots and page_lock show the host's.
void publish()
{
    Settings host = own;
    host.slots = hostSlots;
    host.pageLock = hostLock != 0;
    hmk::page::hotkey(own.menuKey, own.menuMods);
    hmk::page::publish(&own,
                       &host,
                       {
                           .hostOn = hostOn != 0,
                           .hosting = role == HF_SESSION_HOST,
                           .legacy = oldFile != 0,
                       });
}

// entry::gameTick calls this. 1 when Apply was pressed, with the draft in *out.
int take(Settings* out)
{
    return hmk::page::take(out);
}

void add(const HfApi* api, HfMod* mod)
{
    if (!hmk::page::add(kPage))
        return; // the kit's log says why
    char name[48];
    hmk::input::comboName(own.menuKey, own.menuMods, name, sizeof name);
    api->log(mod, "settings menu: %s opens and closes it", name);
}

} // namespace menu
