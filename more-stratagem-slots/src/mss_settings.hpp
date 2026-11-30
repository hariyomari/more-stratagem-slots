#pragma once
#include "mss.hpp"

namespace mss
{

inline uint32_t clamp(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* g_own holds the player's own settings, from the settings file at the start and from the settings menu after.
 * applySettings puts them in force, with slots and page_lock the host's while joined (see "the host's settings").
 * The file is %LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini. HellForge gives the game a %LOCALAPPDATA% of its
 * own that it can write while it runs (userdata\environment\Local in HellForge's folder, or with the sandbox on a copy
 * in the session's folder, copied back when the game closes). The mods folder is read-only for the whole session.
 * Until 0.4.0 the file was mods\more-stratagem-slots.ini, the one a player edits by habit. While it is still there its
 * settings are copied into the new file at every start, and the new file says so at its top. */
typedef struct
{
    uint32_t slots, collapseRows, keyPrev, keyNext, menuKey; /* keys are Windows virtual-key codes */
    uint32_t menuMods; /* KEYMOD_ bits, held with menu_key */
    uint8_t collapse, collapseAnimate, wheel, wheelInvert, page_lock, page_added, pageRearm;
    uint8_t unused; /* always 0, there so the struct has no padding and the menu can memcmp two */
} Settings;
constexpr uint32_t kKeymodCtrl = 1u;
constexpr uint32_t kKeymodShift = 2u;
constexpr uint32_t kKeymodAlt = 4u;
inline const Settings kDefaults = { 8, 2, 'Q', 'E', VK_OEM_PLUS, kKeymodCtrl, 1, 1, 1, 0, 0, 1, 1, 0 };

extern Settings g_own;
extern int g_oldFile;

void clampSettings(Settings* s);
int readText(const wchar_t* path, char* text, DWORD size, int* missing);
int writeSettings(void);
void loadSettings(void);

} // namespace mss
