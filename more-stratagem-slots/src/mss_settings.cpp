/* ---- settings ---------------------------------------------------------------------------------------------------- */
#include "mss_settings.hpp"
#include <type_traits>

namespace mss
{

/* g_own holds the player's own settings, from the settings file at the start and from the settings menu after.
 * applySettings puts them in force, with slots and page_lock the host's while joined (see "the host's settings").
 * The file is %LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini. HellForge gives the game a %LOCALAPPDATA% of its
 * own that it can write while it runs (userdata\environment\Local in HellForge's folder, or with the sandbox on a copy
 * in the session's folder, copied back when the game closes). The mods folder is read-only for the whole session.
 * Until 0.4.0 the file was mods\more-stratagem-slots.ini, the one a player edits by habit. While it is still there its
 * settings are copied into the new file at every start, and the new file says so at its top. */
Settings g_own; /* game thread */
int g_oldFile;  /* mods\more-stratagem-slots.ini was there at the start and its settings were copied */

/* What the kit's schema asks of the struct. */
static_assert(sizeof(Settings) <= hmk::kSettingsMax);
static_assert(std::has_unique_object_representations_v<Settings>, "Settings has padding");
static_assert(offsetof(Settings, menuMods) == offsetof(Settings, menuKey) + sizeof(uint32_t),
              "menu_key's modifiers come right after its key");

void clampSettings(Settings* s) { hmk::settingsClamp(kSchema, s); }

/* Writes g_own to a temporary file first, then moves it over the settings file. */
int writeSettings() { return hmk::settingsWrite(kSchema, &g_own, g_oldFile != 0); }

/* The defaults, then the settings file, then the old file over it when it is there. The settings file is written when
 * the old file was read or it was missing. */
void loadSettings() { g_oldFile = hmk::settingsLoad(kSchema, &g_own).legacy; }

} // namespace mss
