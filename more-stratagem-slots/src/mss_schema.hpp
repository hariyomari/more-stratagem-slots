/* The mod's settings as data. The struct, its defaults, and the table the settings file and the settings menu are made
 * from, with every text a setting has. */
#pragma once
#include <cstddef>
#include <iterator>
#include "mss.hpp"
#include "mss_game.hpp"
#include "mod-kit/hmk_input.hpp"
#include "mod-kit/hmk_settings.hpp"

namespace settings
{

struct Settings
{
    uint32_t slots, collapseRows, keyPrev, keyNext, menuKey; /* keys are Windows virtual-key codes */
    uint32_t menuMods; /* hmk::kCtrl, kShift and kAlt bits, held with menu_key */
    uint8_t collapse, collapseAnimate, wheel, wheelInvert, pageLock, pageAdded, pageRearm;
    uint8_t unused; /* always 0, there so the struct has no padding and the menu can memcmp two */
};
inline constexpr Settings kDefaults = { 8, 2, 'Q', 'E', VK_OEM_PLUS, hmk::input::kCtrl, 1, 1, 1, 0, 0, 1, 1, 0 };

/* A row is a setting, in the order of the file and of the menu. It starts with the key in the file, the kind, the
 * place in Settings, a number's limits and the flags. Then come the file's comment above the key (nullptr when the key
 * shares the comment of the key before it), the menu's group header (nullptr when the row goes under the last one),
 * the menu's row and its hover card. The menu's texts are lower case throughout, as the menu shows them. */
inline constexpr hmk::settings::Setting kSettings[] = {
    { "slots", hmk::settings::Kind::Number, offsetof(Settings, slots), game::kGameSlots, game::kMaxSlots,
      hmk::settings::kHostShared | hmk::settings::kWaitsMission,
      "Stratagem slots in the loadout, 4 to 20. Those that don't fit in the game's stratagem list are split into pages.\n"
      "With 4 the loadout screen stays the game's default, leaving only the paging for what other mods add.\n"
      "In co-op everyone has the host's number of slots.",
      "loadout", "stratagem slots",
      "slots in the loadout, clamped from 4 to 20. stratagems that don't fit in the stratagem list are split into "
      "pages." },

    { "collapse", hmk::settings::Kind::Toggle, offsetof(Settings, collapse), 0, 0, 0,
      "Loadout screen: a loadout of collapse_rows rows of four or more (2 to 5) shows its first row, and a bar that\n"
      "shows and hides the others. With collapse off, every row always shows. With collapse_animate off, the rows\n"
      "show and hide at once.",
      nullptr, "collapse large loadouts",
      "a large loadout shows only its first row, with a bar under it that shows and hides the other rows." },

    { "collapse_rows", hmk::settings::Kind::Number, offsetof(Settings, collapseRows), 2, game::kMaxSlots / game::kPerRow, 0,
      nullptr,
      nullptr, "rows to collapse",
      "how many rows of four a loadout needs before it collapses." },

    { "collapse_animate", hmk::settings::Kind::Toggle, offsetof(Settings, collapseAnimate), 0, 0, 0,
      nullptr,
      nullptr, "animate the collapse",
      "the rows open and close over a moment. when off, they show and hide at once." },

    { "page_prev", hmk::settings::Kind::Key, offsetof(Settings, keyPrev), 0, 0, 0,
      "Keys for the previous and next page, while the stratagem list is open: a letter, a digit, or a Windows\n"
      "virtual-key code.",
      "paging", "previous page key",
      "the key that goes to the previous page while the stratagem list is open." },

    { "page_next", hmk::settings::Kind::Key, offsetof(Settings, keyNext), 0, 0, 0,
      nullptr,
      nullptr, "next page key",
      "the key that goes to the next page while the stratagem list is open." },

    { "page_wheel", hmk::settings::Kind::Toggle, offsetof(Settings, wheel), 0, 0, 0,
      "The mouse wheel switches pages too: wheel up is the next page, or the previous one with page_wheel_invert on.",
      nullptr, "mouse wheel",
      "use the mouse wheel to switch pages while the stratagem list is open." },

    { "page_wheel_invert", hmk::settings::Kind::Toggle, offsetof(Settings, wheelInvert), 0, 0, 0,
      nullptr,
      nullptr, "invert the mouse wheel",
      "wheel up goes to the previous page and wheel down to the next." },

    { "page_lock", hmk::settings::Kind::Toggle, offsetof(Settings, pageLock), 0, 0, hmk::settings::kHostShared | hmk::settings::kWaitsMission,
      "Pages, each on or off:\n"
      "page_lock: no switching while a stratagem is in your hand or being called in. In co-op the host's is used.\n"
      "page_added: stratagems that other mods add during a mission go after your pages, not on every page.\n"
      "page_rearm: Eagle Rearm shows on every page once an Eagle has spent a use, not only on pages with an Eagle.",
      nullptr, "page lock",
      "stops you from switching pages while a stratagem is in your hand or being called in." },

    { "page_added", hmk::settings::Kind::Toggle, offsetof(Settings, pageAdded), 0, 0, hmk::settings::kWaitsMission,
      nullptr,
      nullptr, "added stratagems in pages",
      "stratagems that other mods add during a mission go in pages after yours instead of on every page." },

    { "page_rearm", hmk::settings::Kind::Toggle, offsetof(Settings, pageRearm), 0, 0, 0,
      nullptr,
      nullptr, "eagle rearm on every page",
      "shows eagle rearm on every page once an eagle has spent a use." },

    { "menu_key", hmk::settings::Kind::Combo, offsetof(Settings, menuKey), 0, 0, 0,
      "The keys that open and close the settings menu, a key as for the page keys, F1 to F24, Plus or Minus,\n"
      "with Ctrl+, Shift+ or Alt+ in front if you like (Ctrl+Plus, Ctrl+Shift+M, F7).",
      "menu", "settings menu key",
      "the key that opens and closes this menu, with or without modifier keys." },
};

/* Settings of older versions, each with what the log says after "was not read: ".
 * page_hold from 0.1 isn't read any more. Every file from then has it on and the pages don't need it.
 * per_row, a setting until 0.3.0, isn't read either. The rows are of four, like the game's own. */
inline constexpr hmk::settings::Retired kRetired[] = {
    { "page_hold", "pages change at any time now. page_lock = on brings the old behaviour back" },
    { "per_row", "the rows are of four" },
};

inline constexpr hmk::settings::Schema kSchema = { "More Stratagem Slots", "more-stratagem-slots.ini", kSettings,
                                         std::size(kSettings), kRetired, std::size(kRetired), &kDefaults,
                                         sizeof(Settings) };

} // namespace settings
