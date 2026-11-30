// The mod's settings as data. The struct, its defaults, and the table the settings file and the
// settings menu are made from, with every text a setting has.
#pragma once

#include "mod-kit/hmk_input.hpp"
#include "mod-kit/hmk_settings.hpp"
#include "mss.hpp"
#include "mss_game.hpp"

#include <cstddef>
#include <iterator>

namespace settings
{

struct Settings
{
    uint32_t slots;
    uint32_t collapseRows;
    uint32_t keyPrev; // keys are Windows virtual-key codes
    uint32_t keyNext;
    uint32_t menuKey;
    uint32_t menuMods; // hmk::input::kCtrl, kShift and kAlt bits, held with menuKey
    uint8_t collapse;
    uint8_t collapseAnimate;
    uint8_t wheel;
    uint8_t wheelInvert;
    uint8_t pageLock;
    uint8_t pageAdded;
    uint8_t pageRearm;
    uint8_t unused; // always 0, there so the struct has no padding and the menu can memcmp two
};

inline constexpr Settings kDefaults = {
    .slots = 8,
    .collapseRows = 2,
    .keyPrev = 'Q',
    .keyNext = 'E',
    .menuKey = VK_OEM_PLUS,
    .menuMods = hmk::input::kCtrl,
    .collapse = 1,
    .collapseAnimate = 1,
    .wheel = 1,
    .wheelInvert = 0,
    .pageLock = 0,
    .pageAdded = 1,
    .pageRearm = 1,
    .unused = 0,
};

// A row is a setting, in the order of the file and of the menu. `comment` is the file's comment
// above the key, left out when the key shares the comment of the key before it. `group` is the
// menu's header, left out when the row goes under the last one. The menu's texts are lower case
// throughout, as the menu shows them.
inline constexpr hmk::settings::Setting kSettings[] = {
    {
        .key = "slots",
        .kind = hmk::settings::Kind::Number,
        .offset = offsetof(Settings, slots),
        .min = game::kGameSlots,
        .max = game::kMaxSlots,
        .flags = hmk::settings::kHostShared | hmk::settings::kWaitsMission,
        .comment =
            "Stratagem slots in the loadout, 4 to 20. Those that don't fit in the game's stratagem list are split into pages.\n"
            "With 4 the loadout screen stays the game's default, leaving only the paging for what other mods add.\n"
            "In co-op everyone has the host's number of slots.",
        .group = "loadout",
        .label = "stratagem slots",
        .tip =
            "slots in the loadout, clamped from 4 to 20. stratagems that don't fit in the stratagem list are split into "
            "pages.",
    },
    {
        .key = "collapse",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, collapse),
        .comment =
            "Loadout screen: a loadout of collapse_rows rows of four or more (2 to 5) shows its first row, and a bar that\n"
            "shows and hides the others. With collapse off, every row always shows. With collapse_animate off, the rows\n"
            "show and hide at once.",
        .label = "collapse large loadouts",
        .tip =
            "a large loadout shows only its first row, with a bar under it that shows and hides the other rows.",
    },
    {
        .key = "collapse_rows",
        .kind = hmk::settings::Kind::Number,
        .offset = offsetof(Settings, collapseRows),
        .min = 2,
        .max = game::kMaxSlots / game::kPerRow,
        .label = "rows to collapse",
        .tip = "how many rows of four a loadout needs before it collapses.",
    },
    {
        .key = "collapse_animate",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, collapseAnimate),
        .label = "animate the collapse",
        .tip = "the rows open and close over a moment. when off, they show and hide at once.",
    },
    {
        .key = "page_prev",
        .kind = hmk::settings::Kind::Key,
        .offset = offsetof(Settings, keyPrev),
        .comment =
            "Keys for the previous and next page, while the stratagem list is open: a letter, a digit, or a Windows\n"
            "virtual-key code.",
        .group = "paging",
        .label = "previous page key",
        .tip = "the key that goes to the previous page while the stratagem list is open.",
    },
    {
        .key = "page_next",
        .kind = hmk::settings::Kind::Key,
        .offset = offsetof(Settings, keyNext),
        .label = "next page key",
        .tip = "the key that goes to the next page while the stratagem list is open.",
    },
    {
        .key = "page_wheel",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, wheel),
        .comment =
            "The mouse wheel switches pages too: wheel up is the next page, or the previous one with page_wheel_invert on.",
        .label = "mouse wheel",
        .tip = "use the mouse wheel to switch pages while the stratagem list is open.",
    },
    {
        .key = "page_wheel_invert",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, wheelInvert),
        .label = "invert the mouse wheel",
        .tip = "wheel up goes to the previous page and wheel down to the next.",
    },
    {
        .key = "page_lock",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, pageLock),
        .flags = hmk::settings::kHostShared | hmk::settings::kWaitsMission,
        .comment =
            "Pages, each on or off:\n"
            "page_lock: no switching while a stratagem is in your hand or being called in. In co-op the host's is used.\n"
            "page_added: stratagems that other mods add during a mission go after your pages, not on every page.\n"
            "page_rearm: Eagle Rearm shows on every page once an Eagle has spent a use, not only on pages with an Eagle.",
        .label = "page lock",
        .tip =
            "stops you from switching pages while a stratagem is in your hand or being called in.",
    },
    {
        .key = "page_added",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, pageAdded),
        .flags = hmk::settings::kWaitsMission,
        .label = "added stratagems in pages",
        .tip =
            "stratagems that other mods add during a mission go in pages after yours instead of on every page.",
    },
    {
        .key = "page_rearm",
        .kind = hmk::settings::Kind::Toggle,
        .offset = offsetof(Settings, pageRearm),
        .label = "eagle rearm on every page",
        .tip = "shows eagle rearm on every page once an eagle has spent a use.",
    },
    {
        .key = "menu_key",
        .kind = hmk::settings::Kind::Combo,
        .offset = offsetof(Settings, menuKey),
        .comment =
            "The keys that open and close the settings menu, a key as for the page keys, F1 to F24, Plus or Minus,\n"
            "with Ctrl+, Shift+ or Alt+ in front if you like (Ctrl+Plus, Ctrl+Shift+M, F7).",
        .group = "menu",
        .label = "settings menu key",
        .tip = "the key that opens and closes this menu, with or without modifier keys.",
    },
};

// Settings of older versions, each with what the log says after "was not read: ".
// page_hold from 0.1 isn't read any more. Every file from then has it on and the pages don't need
// it. per_row, a setting until 0.3.0, isn't read either. The rows are of four, like the game's own.
inline constexpr hmk::settings::Retired kRetired[] = {
    {
        .key = "page_hold",
        .note = "pages change at any time now. page_lock = on brings the old behaviour back",
    },
    {
        .key = "per_row",
        .note = "the rows are of four",
    },
};

inline constexpr hmk::settings::Schema kSchema = {
    .title = "More Stratagem Slots",
    .file = "more-stratagem-slots.ini",
    .settings = kSettings,
    .count = std::size(kSettings),
    .retired = kRetired,
    .retiredCount = std::size(kRetired),
    .defaults = &kDefaults,
    .size = sizeof(Settings),
};

} // namespace settings
