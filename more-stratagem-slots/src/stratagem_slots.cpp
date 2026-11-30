/* More Stratagem Slots: more than four stratagem slots in the HELLDIVERS 2 loadout.
 *
 * Loadout: every loadout card shows slots 5..N in rows of four under the game's four, filled from the loadout record,
 * and the loadout screen's commit keeps them in the record with the uses the game itself computes. So a loadout of more
 * than four shows, saves and goes into the mission. A loadout of many rows starts folded: the game's row only, and a
 * strip under it that shows the other rows and hides them again. See "the fold strip".
 * Picking: the extra slots take focus (controller/keyboard: down from the game's four; mouse: hover and click), the
 * picker opens on them and writes into them, and after a pick the picker moves on to an empty extra slot once the
 * game's four are full. The game's own focus index never leaves the values it knows (0-11): an extra slot's focus is
 * this mod's, with the game's focus parked on slot 4 (index 3) so the picker opens in stratagem mode, and the picker's
 * target slot (screen + 10268) is then set to 4 + k.
 * Pages: the game's in-mission list holds 16 in all (its lists of 16, research/audit-findings.md). Past that, the
 * picks take turns in it a page at a time (Q/E while the list is open); the rest wait in this mod with their uses and
 * cooldowns. See "pages". The page changes at any time: a stratagem in hand stays in the list through the change. See
 * "the stratagem in hand".
 * Four slots (slots = 4): no extra slots, so the loadout screen is left to the game (none of its hooks go in until the
 * count first goes above 4). The pages and the guards on the limit of 16 still do, for what other mods add to the list.
 * Settings (see "settings"): read at the start, changed in the game by the settings menu (see "the settings menu") and
 * saved under the game's %LOCALAPPDATA%, with slots and page_lock following the host in co-op (see "the host's
 * settings"). Every loadout card builds all 16 extra slots and shows the count in force, following a change at once
 * (Recount); the local card has a count control under its slots (see "the count control").
 *
 * game.dll 25480438; research and RVAs in research/README.md ("The loadout card"):
 *   panel P = card + 23416. P + 36544: the 4 slot widgets (0x12A8 each, type at +0x128C). The panel's fields continue
 *   right after them, so the extra widgets live in memory this mod allocates (never freed: the widget tree points at
 *   them), as children of P like the game's own.
 *   LoadoutCard_BuildPanel(P) 0x1893F30 builds the panel; LoadoutCard_RefreshFromLoadout(P, loadout, expanded, force)
 *   0x1895A20 fills the four from the record; LoadoutScreen_CommitSlotsToLoadout(P, loadout) 0x18966A0 clears the
 *   record's slots and writes the four back, each with its uses (base + ship upgrades). */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "hellforge_mod.h"
#include "more_stratagem_slots.h" /* the functions other mods call (see "exports") */

#include "mss_game.inc"
#include "mss_state.inc"
#include "mss_lo_panels.inc"
#include "mss_lo_strip.inc"
#include "mss_lo_count.inc"
#include "mss_lo_widgets.inc"
#include "mss_lo_remote.inc"
#include "mss_lo_focus.inc"
#include "mss_lo_hooks.inc"
#include "mss_mi_pages.inc"
#include "mss_mi_parking.inc"
#include "mss_mi_hand.inc"
#include "mss_mi_rearm.inc"
#include "mss_mi_eagles.inc"
#include "mss_mi_label.inc"
#include "mss_mi_wheel.inc"
#include "mss_mi_update.inc"
#include "mss_exports.inc"
#include "mss_tick.inc"
#include "mss_settings.inc"
#include "mss_host.inc"
#include "mss_apply.inc"
#include "mss_menu.inc"
#include "mss_entry.inc"
