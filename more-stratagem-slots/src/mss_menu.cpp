// ---- the settings menu --------------------------------------------------------------------------
#include "mss_menu.hpp"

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

// The menu is this mod's page (hmk::page) in the settings menu hariyomari's mods share, a screen
// over the game (add_screen, SDK 17). The page has a row for every setting in settings::kSchema and
// Apply. The kit draws it on HellForge's render thread and watches the menu's key on the game
// thread. Apply hands the page's draft to entry::gameTick (take), and entry::gameTick saves it,
// applies it and shows the result back (publish).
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

// entry::gameTick calls this to refresh what the menu shows. While joined, the rows of slots and
// page_lock show the host's.
void publish()
{
    Settings host = own;
    host.slots = hostSlots;
    host.pageLock = hostLock != 0;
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

void add()
{
    hmk::page::add(kPage); // the kit's log says why when it can't
}

} // namespace menu
