# More Stratagem Slots

<small>_Disclaimer: This was made using Claude Code. Opus 5.5 was used for the research and implementation._</small>

A mod for [HellForge](https://github.com/SkyeShade/HellForge) allowing you to bring up to a maximum of 20 stratagems. It reuses the existing stratagem widget on the loadout screen for seamless selection.

**Requires HellForge 0.5.0-beta or later, for game build 25480438.**

## Preview

<p>
  <img src="assets/demo/loadout-fill-folded-12.png" width="264">
  <img src="assets/demo/loadout-fill-unfolded-12.png" width="264">
  <img src="assets/demo/loadout-fold-demo-20.gif" width="250">
</p>

<p>
  <img src="assets/demo/stratagem-paged-static-20.png" width="300">
  <img src="assets/demo/stratagem-paged-demo-20.gif" width="441">
</p>

## Installation

1. Download the latest release from the [Releases](https://github.com/hariyomari/more-stratagem-slots/releases/latest) page.
2. Open the HellForge launcher, go to the Mods page and press Add mods...
3. Pick the zip. You don't need to unpack it.
4. Make sure the mod is switched on, then start the game.

You can also drop the zip directly into your HellForge `mods` folder. That is the `mods` folder inside the folder HellForge is installed in, `%USERPROFILE%\Documents\HellForge\mods` by default.

## Usage

By default, you can press Q/E or MWHEEL UP/DOWN to scroll through the list of pages. If you have more than one page, the page you're on shows in the top right of the stratagem list, such as `1/3`.

The controls can be configured in the settings (see [Settings](#settings)).

On the loadout screen the slots are in rows of four. With 2 or more rows the card starts collapsed: it shows the first row, and a bar under it with the number of slots it hides (SHOW [+12] for 16 slots). Click the bar to show the other rows, and click it again (HIDE [-12]) to hide them.

Your own card has a bar under its slots with the number of stratagem slots in it. Click - or +, use the mouse wheel over it, or click the number, type a new one and press Enter. Every card on the screen follows at once, and a slot you take away is emptied. In co-op only the host has the bar.

## Settings

Press Ctrl + Plus in the game to open the settings (the + of the main keyboard or the numpad). Change what you like and press APPLY.

In co-op, settings marked with a crown use the host's value for everyone in the lobby.

The settings are saved in `more-stratagem-slots.ini` in the `userdata\environment\Local\hariyomari` folder inside the folder HellForge is installed in, `%USERPROFILE%\Documents\HellForge\userdata\environment\Local\hariyomari` by default.

| Setting             | Default     | Shared | Description                                                                                                                                                                                                                          |
| ------------------- | ----------- | ------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `slots`             | `8`         | yes    | The number of stratagem slots in the loadout, from 4 to 20. In co-op the host's is used. See below the table for what 4 does.                                                                                                        |
| `collapse`          | `on`        | no     | Collapses a loadout of many rows on the loadout screen (see [Usage](#usage)). With `off` the card always shows every row and has no bar.                                                                                             |
| `collapse_rows`     | `2`         | no     | How many rows of four a loadout needs to be collapsed, from 2 to 5.                                                                                                                                                                  |
| `collapse_animate`  | `on`        | no     | Opens and closes the collapsed rows over a moment. With `off` they show and hide at once.                                                                                                                                            |
| `page_prev`         | `Q`         | no     | The key for the previous page, while the stratagem list is open. A letter, a digit, F1 to F24, Plus, Minus, or a Windows virtual-key code.                                                                                           |
| `page_next`         | `E`         | no     | The key for the next page.                                                                                                                                                                                                           |
| `page_wheel`        | `on`        | no     | Allows the mouse wheel to switch pages while the stratagem list is open. Wheel up is the next page and wheel down the previous one.                                                                                                  |
| `page_wheel_invert` | `off`       | no     | Turns the mouse wheel around, so wheel up is the previous page and wheel down the next one. Only takes effect with `page_wheel` on.                                                                                                  |
| `page_lock`         | `off`       | yes    | Stops you from switching pages while a stratagem is in your hand or being called in. With `off` you can switch at any time, and a stratagem in your hand stays in the list until it has been called in. In co-op the host's is used. |
| `page_added`        | `on`        | no     | Puts stratagems that other mods add to your list during a mission in the pages after your own. With `off` they stay on every page, which leaves less room for yours.                                                                 |
| `page_rearm`        | `on`        | no     | Shows Eagle Rearm on every page once an Eagle has spent a use, so you can rearm from any page. With `off` it only shows on the pages that hold an Eagle. Either way it rearms the Eagles on every page.                              |
| `menu_key`          | `Ctrl+Plus` | no     | The keys that open and close the settings menu. A key as for the page keys, with `Ctrl+`, `Shift+` or `Alt+` in front if you like (`Ctrl+Shift+M`, `F7`).                                                                            |

The game's stratagem list holds 16 at most, including its own (Reinforce, Resupply, SOS Beacon and so on). When your stratagems don't fit, they are split into pages. Only the page shown can be called in, and each stratagem keeps its uses and cooldown while on another page.

With `slots = 4` the loadout screen stays the game's default, leaving only the paging. If the game started with 4, the loadout screen has no count bar until you raise `slots` in the settings menu and open the loadout screen again. When other mods add stratagems to your list during a mission, those go into pages after your four, with the same keys.

### Upgrading from an older version

If you're upgrading from an older version, delete `more-stratagem-slots.ini` from your HellForge `mods` folder and use the settings menu instead. Start the game once first if you want to keep your old settings.

Since 0.3.2, `slots = 4` no longer switches the mod off. To turn the mod off, switch it off on the launcher's Mods page.

`per_row` and `page_hold` from older versions are no longer read.

## Troubleshooting

### My changes in the menu are gone after a restart

You still have `more-stratagem-slots.ini` from an older version in your HellForge `mods` folder, and it replaces your settings each time the game starts. Delete it.

### The settings menu doesn't open

Another program or mod may use the same keys. With the game closed, change `menu_key` in the settings file (see [Settings](#settings)), for example to `Ctrl+Shift+M`.

### Something else is wrong

Open an issue on [GitHub](https://github.com/hariyomari/more-stratagem-slots/issues) and say what happened. Attach `mod-hariyomari.more-stratagem-slots.log` and `modloader.log` from the session it happened in. They are in the `game` folder of the newest folder in `logs\sessions`, inside the folder HellForge is installed in.

## For mod authors

Other HellForge code mods can read the slots past the first four with the functions in [`more_stratagem_slots.h`](more-stratagem-slots/src/more_stratagem_slots.h). Look them up in `stratagem_slots.dll` with `GetProcAddress` once the game has loaded.

- `mss_slots` gives the number of slots in force, which can change while the game runs.
- `mss_get_slots` gives a loadout card's slots, 5 and up included. An open loadout screen's cards follow a change at once.
- `mss_page`, `mss_page_count`, `mss_picks` and `mss_set_page` cover the pages during a mission.

Setting a slot needs nothing from this mod. Call the game's slot setter with slot 4 and up, as you would for the first four, and the mod puts the stratagem in its extra slots.

## Building

HellForge builds the mod from its source when the game starts, so you don't need to build anything to play. To make the release zip yourself, run `scripts\package.bat` (or `scripts/package.sh`) with your HellForge folder:

```powershell
.\scripts\package.bat $env:USERPROFILE\Documents\HellForge        # default HellForge install location
```

The zip is written to `dist`.

## License

[MIT](LICENSE)
