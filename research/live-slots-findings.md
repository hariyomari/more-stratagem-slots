# Changing the slot count while the game runs

Research for 0.4.0 into whether `slots` can change without a restart, and follow the host in co-op. Read on
2026-11-29 from this mod's source, HellForge's source and docs (commit 059f77f1), the Vanilla Plus Megapack
(`examples/mods/vanilla-plus-megapack` in HellForge) and the GFL2 character kits. Nothing here has been tried in game.
Each claim says whether it was read from source, taken from the earlier notes, or still needs a session.

**Verdict.** Possible. A changed count takes effect at the next build of the loadout screen. The settings can be saved
from the game, and the host's count can reach every player in the lobby, joiners included. All of that works on SDK 16,
the mod's SDK now. A control the mod draws itself on the loadout card also stays on SDK 16. A settings screen of
HellForge's (SDK 17 or 19) needs HellForge 0.5.0-beta, so that requirement is a choice.

## 1. Where the value lives

### The .ini in mods\ can't change during a session

Read from source. `ModsHold.Take` (`src/HellForge.Core/ModsHold.cs:24`, from `PlaySession.cs:293`) opens every file
under `mods\` with `FileShare.Read` for the whole session, except HellForge's own (`ModsHold.Writable`).
`more-stratagem-slots.ini` isn't one of those. No process can open it for writing or rename over it until the session
ends. That covers Notepad, an editor that saves to a temporary file and renames it, and the mod itself (the error 32 in
`availability-findings.md`). The hold is taken whether the sandbox is on or off.

### HellForge redirects the game's AppData, and that folder is writable

Read from source. HellForge starts the game with `APPDATA`, `LOCALAPPDATA` and `TEMP` pointing inside the installation.
`PrepareProfileFolder` picks the folder (`PlaySession.Sandbox.cs:111`), and the Windows launch passes it to
`HostBoundedProcess` (`PlaySession.cs:1060`), which sets the variables (`HostBoundedProcess.cs:32`). The folder is:

- Without the sandbox, `<installation>\userdata\environment\Local`.
- With the sandbox, a copy of `userdata\environment` in the session's `gameOut` folder, which carries the low-integrity
  label (`docs/steam-bridge.md:359`). The game can write there. At the session's end the copy goes back to
  `userdata\environment` (`PlaySession.CleanUp.cs:432`), once the game's job is empty, files only, with a size limit.

Other mods already save there.

- Vanilla Plus Megapack keeps its settings in `%LOCALAPPDATA%\CowboyBingus\VanillaPlusMegapack\settings.ini`, and its
  MODS tab writes the file when a change is applied (`mom.h`, `mom_apply_pending`). Its alpha test list says
  "Changes stick after a restart".
- The GFL2 kits read their own `.ini` first, then `%LOCALAPPDATA%\HellForgeMods\<kit>.ini` over it, and write the
  second one when their options screen closes (`kitbase/kb_options.h:24`, `:315`).

What this means for the mod:

- It can save settings at any time, with the sandbox on or off. That also fixes the case where the mod can't create
  its settings file with the sandbox on (README, "The settings file isn't there"), since it could create this one.
- The player can still edit the file by hand, at
  `<installation>\userdata\environment\Local\<folder>\more-stratagem-slots.ini`, with the game closed. With the sandbox
  on, an edit made during a session is never seen, and the copy-back overwrites it.
- Old installs keep working if the mod reads `mods\more-stratagem-slots.ini` first and the AppData file over it, as
  the kits do.
- Needs a session. A sandboxed session that ends with the game's job not empty skips the copy-back
  (`PlaySession.CleanUp.cs:427`). Check what a crash leaves.

### No settings API in HellForge itself

Read from source. `hellforge_mod.h` has no per-mod setting the Mods page shows or the game can change. "Change mods
without restarting" re-runs a mod declaring `"live": true` when its files change (`docs/mods.md:116`), which doesn't
help a file that is held.

## 2. A settings screen in the game

### The megapack's MODS tab

Read from source. HellForge bundles the C megapack as its Vanilla Plus (`mods\vanilla-plus-megapack`, its README).
It has a full MODS tab (`src/components/mod_options_menu`), but the tab lists only the pack's own registry
(`vpm_option`, `MOM_MAX_OPTIONS`) and the pack's component switches. The DLL exports nothing another code mod can
register with. Its only exports are `hellforge_mod_init`, `hellforge_mod_unload` and Know Your Constellation's Lua
bridge. `register_option` appears only in comments about the Lua release it was ported from. The bundled copy doesn't
ship or start any Lua part either (its README, "HellForge's bundled copy").

The GFL2 kits reach the tab through the Lua release of Mod Options Menu. Their HUD scripts call
`menu.register_option(...)` ("Mod Options Menu by CowboyBingus, its public api 1", `mods/alva/hud-src/alva_hud.lua:475`),
and their manifest says the HUD needs Bingus Shared Loader and HD2Runtime. For this mod that would mean a Lua part, the
Lua megapack and those two mods, which rules it out as the main way. The kits themselves moved their numbers to their
own F9 screen once HellForge could draw one (`alva_hud.lua:517`).

### HellForge's own screens

Read from the docs and changelog. Both shipped in 0.5.0-beta.

- SDK 17 `add_screen` (`docs/modding/overlay.md`). The mod draws a screen of its own over the game, opened by a key
  or by `screen_show`. It is drawn on the overlay host's render thread, so a change must wait for the game thread to
  apply it. The GFL2 kits' F9 screen is built this way.
- SDK 19 `ui_open` (`docs/modding/ui.md`). A XAML screen in the game's own NoesisGUI, with the game's fonts and controls.

Either one raises the manifest to `"sdk": 17` or more, and HellForge 0.4.0-beta then refuses to load the mod. The
README says 0.4.0-beta or later today.

### A control of the mod's own

Taken from the earlier notes. The mod already draws its own nodes on the loadout card (the fold strip, through the
game's node, text and frame code) and reads its own keys (the page keys, the wheel thread). A count control drawn
the same way, such as SHOW [+12] getting a - and a + beside it, or a key while the loadout screen is open, needs no
new SDK. It would apply at the next build like any other change, so it would have to say so on the card. Together with
the AppData file it persists, so 0.4.0 can stay on HellForge 0.4.0-beta.

## 3. Applying a new count in the game

Read from this mod's source, with the card build timing from `loadout-fold-findings.md`.

- **When.** The loadout screen builds its cards anew on every visit. A count that changes takes effect at the next
  build. Changing a card while it is shown would mean taking widgets out of the node tree, and only the game's
  add-child (0x144C5C0) is mapped. The cards are built together (`BuildPanel` resets `g_folded` for the whole
  screen), so the new count must not land between two cards of one build. Needs a session: a reliable sign that no
  loadout screen is up. One candidate is that the per-frame hover hook (`Hover`) has stopped running, but whether it
  stops during the picker isn't known.
- **Widget memory.** `AddPanel` (`stratagem_slots.c:572`) sizes each card's widget block by `g_extra`, puts the fold
  strip right after it, and reuses the block for a card that comes back at the same address. A larger count would
  write past it. Allocate for `MAX_EXTRA` (16 widgets of 0x12A8, about 75 KB a card) with the strip at a fixed offset,
  and keep the count each card was built with.
- **Crossing 4.** With `slots = 4` the mod skips both the loadout code checks and the loadout hooks
  (`stratagem_slots.c:3554`, `:3610`). For a count that can go above 4 later, check the code at `GameLoaded` always
  and either hook always (each detour passing straight through while there are no extra slots) or hook on the first
  count above 4 (hooks already go in at runtime, from `Tick`). Following the host forces this. A player who starts
  with 4 may join a host with 12. A third gate is in `hellforge_mod_init` (`:3733`), which subscribes to
  `HF_ON_MESSAGE` only with extra slots, so that player would never get the other players' picks 5 and up. The
  message and `HF_ON_SHARE` subscriptions have to be made whatever the count.
- **Values from the start.** `g_rows` and `g_fold_wanted` (`:3724`) and `g_fold_on` (`:3654`) are computed once and
  need recomputing with the count. `Clamp` keeps 4 to 20 as now.
- **Missions.** No code from the pages on reads `g_slots` or `g_extra`. The pages work from the committed loadout, so a
  count changed during a mission applies at the next loadout screen.
- **A lower count.** Nothing trims a record that holds more picks than the count until the next commit (a pick), and
  the extra entries would go into the mission. Restarting with a lower count may already do this today. Needs a
  session. The fix is trimming at the build, or at the commit before the mission.
- **The profile.** `Profile_SaveLoadout` saves what the record holds, so trimming the record also drops the picks past
  the count from the profile. For a player following a host with fewer slots, that means losing their own loadout.
  Keep the picks past the count in the mod's settings file and put them back when the count grows again.
- **Exports.** `mss_slots()` would change during a session. The header doesn't promise it stays fixed, but the DiverKit
  test patch reads it once at start (`diverkit-mss-test/mss-test.patch:251`). Say in the header that it can change.

## 4. Following the host in co-op

Read from the SDK header. The mod channel is SDK 16, which the mod already uses for other players' cards.

- `hf->session` gives the role, `HF_SESSION_SOLO`, `HF_SESSION_HOST` or `HF_SESSION_JOINER`, with a version that
  changes on every change.
- The shared table (`share_set`, `share_get`, `HF_ON_SHARE`) holds rows that only the host sets. Every machine in the
  lobby holds them, and **a late joiner gets them all when it joins**. Rows last until the host removes them or the
  lobby ends. Values up to 64 bytes.

How it would work:

- The host puts its count in one row and updates it when the count changes.
- A joiner uses the row's count while it is joined, and its own setting again once solo or hosting. Its own setting is
  never overwritten.
- The joiner's settings screen shows the count as the host's while joined.
- Everyone runs the same version, since HellForge's modlist matching enforces that for a gameplay mod.
- The 16-entry limit of the game's lists and network arrays stays as it is, and so do the pages. Each player's HUD
  still pages its own picks.

Needs a session.

- A joiner that drops into a mission builds its loadout screen soon after joining. Does the row arrive before that
  build? If not, the first build uses the joiner's own count and the next one corrects it.
- A host that changes the count while others are on the loadout screen reaches them at their next build.
- What `HF_ON_SHARE` and `share_get` give a host's machine for its own rows.
- What happens when the host leaves, the lobby ends or the role changes (the session's `version`). The row goes when
  the lobby ends, and the player should go back to their own count at their next build.

## Decisions for 0.4.0 (2026-11-29)

1. Settings are changed in a settings menu, an SDK 17 overlay screen (`add_screen`) with an Apply button. 0.4.0 needs
   HellForge 0.5.0-beta. F10 opens it for now. The key is a placeholder until a better way to open the menu is found.
   A host who wants another count backs out of the loadout screen, changes it in the menu and applies.
2. Optional, after the menu works. A + and a - beside the fold strip on the loadout screen, only if a change can reach
   the other players while they are on it. The idea to try is building all 16 extra widgets on each card and hiding
   the ones past the count.
3. The loadout hooks go in only once the count first goes above 4, for compatibility with other mods. The message and
   shared table subscriptions are made whatever the count.
4. `slots` and `page_lock` follow the host in co-op. Every other setting (the page keys, the wheel settings,
   `page_rearm`, `page_added`, the collapse settings) stays the player's own.

## What was built (2026-11-29, not run in the game yet)

In `more-stratagem-slots/src/stratagem_slots.c`. The sections "settings", "the host's settings", "settings in force",
"the settings menu" and "the count's changes on the local card" describe each part.

- **Settings file.** `%LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini` (`HellForgeMods` during
  development). The mod reads it at the start, then the
  old `mods\more-stratagem-slots.ini` over it when that file is there, and writes the new file with a note at its top
  that the old one is still in use. The template `.ini` is gone from the mod's folder, since a copy of it in `mods`
  would bring the old file back. A throwaway test (the source with a fake API) checked the defaults, the migration,
  a save, the old file winning at the next start, its removal and out-of-range values.
- **Menu.** An SDK 17 overlay screen on `menu_key` (F10 by default; the screen takes its key when it is added, so a
  new key works from the next start), drawn on the render thread. It opens anywhere, but Apply is off during a mission
  and its loading, and says so. Apply hands a draft to `Tick` under an SRW lock, and `Tick` saves it.
- **When settings apply.** Outside a mission only (the game states MISSION and PREPARE_MISSION hold every change back,
  the host's too), so a mission plays with the settings it started with. Each card keeps the count it was built with
  (`build_extra`, set in the `BuildPanel` hook), so a new count shows at the next build. That replaced the need to know
  whether a loadout screen is up.
- **Hooks.** The loadout screen's code is checked whatever the count. Its hooks go in with the rest when the count is
  above 4 then, or the first time it goes above 4 (`InstallLoadoutHooks`). After such a late install, a card built
  before it gets no extra slots until its next build. A mismatch of that code now leaves 4 slots and the pages, where
  0.3.3 switched the whole mod off.
- **Co-op.** The host shares `{slots, page_lock}` in one shared-table row, re-set on a change of the session's role or
  version and retried every 5 s after a refusal. A joiner uses the row while it is there. The message channel is
  subscribed whatever the count.
- **A lower count.** After a refresh of the local card, when its record holds more picks after the first four than the
  card has slots, or the card has room for kept picks, the mod calls the game's `LobbyCard_CommitAndBroadcast(card, -1)`
  (0x189D120) at the card's next hover. The commit keeps what it cuts off in `g_kept`, and the settings file saves
  those of the game's own types (below 150). Mod-added stratagems are kept for the session only, as their numbers can
  change between starts. A pick put back stays kept until the player's next pick, since the profile only saves then.
- **Not built.** The + and - beside the fold strip. A card's extra slots are made at its build, so a change can't reach
  a screen that is already up.

## Needs a session (0.4.0)

- The menu opens on F10 and draws inside the screen at 16:9 and 21:9. Apply saves, and a restart keeps it.
- With the old file in `mods`, the menu shows the note, and the new file has it at its top.
- 8 to 12 to 8 slots without a restart. The next loadout screen shows the new count, the extra picks are cut and kept
  in the file, and they come back when the count goes up again.
- Starting at 4, then going above 4 on the ship. The hooks go in late, and the next loadout screen has the extra slots.
- Solo: the log line "its record ... names no player" would mean the local record has no peer id in solo, and the cut
  doesn't happen there.
- Co-op, a host at 12 and a joiner at 8. The joiner's next loadout screen shows 12 and the host's page lock, and goes
  back to 8 after leaving. A late joiner gets the host's count too.
- A drop-in mid-mission. Does the row arrive before the joiner's loadout screen is built?

## After the first tests (2026-11-29)

Tested in game, solo and with two installations in co-op, joining late on the loadout screen and in a mission. These
replace parts of "What was built" above.

- **The count changes on an open loadout screen.** Every card builds all 16 extra slots and shows the count in force
  (`Recount`), so the per-card count from the build (`build_extra`) only matters for a card the hooks didn't see built.
  A slot taken away is emptied, and the local card is committed again to cut the record.
- **No kept picks.** They are gone: after an abort the game handed back an empty loadout, and the kept picks filled
  slots 5 to 20 while the first four stayed empty. The `kept` line of a settings file from a test build is not read.
- **A count control on the local card**, under the fold strip: -, the count and +, outlined like the strip. A click,
  the mouse wheel over it (the wheel's low-level hook), or the count typed after a click on it. While typing, a
  low-level keyboard hook on the same thread takes every key (Windows keys and Alt+Tab aside), and lets go 250 ms after
  the card stops updating. Hidden while joined; off during a mission.
- **Hover on the control** keeps its last value while a part waits for its layout (a frame drawn thicker makes its box
  wait a frame), as the strip's does. Without it the outlines flickered and clicks and the wheel were missed.
- **A fold per card.** Each card's strip folds that card only. Another player's card takes no input of the game's, so
  its strip's click is read from the left button while the mouse is over it.
- **The booster picker** (picker mode 5; its close sets the mode back to 0) lays the card out as the stratagem picker
  does, one row: the game's four with the booster box, no strip and no control.
- **The menu key** takes Ctrl, Shift and Alt (`Ctrl+Plus` by default, the numpad's + too). A screen's own key can't
  have modifiers, so the screen has none and the mod watches the keys (`MenuKeyTick`); a new key works at once.
- **Apply during a mission.** The page keys, the wheel, `page_rearm` and the collapse settings apply at once; slots,
  `page_lock` and `page_added` wait for the mission's end, and their rows say so.
- **The menu leaves the game moving.** HellForge's `backdrop` is a still of the frame the screen opened on, which looked
  like the game had paused; the menu dims the screen with a plain rectangle instead. It is also smaller (720 units
  wide, centred).
- **The menu, redesigned from a mockup** (2026-11-29). 460 units wide, lower case, greys, the game's two
  faces (no italic: HellForge's screens have none). Groups "loadout", "paging" and "menu"; every control 92 units wide.
  A hover card at the mouse over any row: the default in the heavier face, then the description. A solid crown beside
  slots and page lock (grey: shared in co-op; gold: using the host's), an asterisk on a row changed but not applied, the
  mouse wheel on the number rows, the version (read from `hellforge-mod.json`) beside the title, and dragging by the
  title line. No setting needs a restart.
