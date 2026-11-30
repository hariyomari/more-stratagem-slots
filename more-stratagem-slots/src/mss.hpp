// More Stratagem Slots: more than four stratagem slots in the HELLDIVERS 2 loadout.
//
// On the loadout screen every card shows slots 5..N in rows of four under the game's four, and the
// screen's commit keeps them in the loadout record, so they save and go into the mission. The
// game's focus index never leaves the values it knows (0-11), so an extra slot's focus is this
// mod's (see "focus").
// The game's in-mission list holds 16. Past that the picks take turns in it a page at a time (see
// "pages"), and the rest wait in this mod with their uses and cooldowns.
// With slots = 4 the loadout screen is left to the game. The pages still work, for what other mods
// add to the list. The settings are read at the start and changed in the game from the settings
// menu. In co-op slots and page_lock follow the host.
//
// Every file includes this header. mss_game has the game's addresses and layouts, mss_game_code the
// code patterns the start checks, mss_state the globals, mss_lo_* the loadout screen and mss_mi_*
// the mission. The rest hold the exports, the settings and the start. Each .cpp begins with a
// banner, and other comments name a section by it. Its .hpp declares what the other files use.
// mod-kit/ is hariyomari-mod-kit (namespace hmk), the parts this mod shares with others.
//
// game.dll 25480438; research and RVAs in research/README.md ("The loadout card"):
//   panel P = card + 23416. P + 36544: the 4 slot widgets (0x12A8 each, type at +0x128C). The
//   panel's fields continue right after them, so the extra widgets live in memory this mod
//   allocates (never freed: the widget tree points at them), as children of P like the game's own.
//   LoadoutCard_BuildPanel(P) 0x1893F30 builds the panel; LoadoutCard_RefreshFromLoadout(P,
//   loadout, expanded, force) 0x1895A20 fills the four from the record;
//   LoadoutScreen_CommitSlotsToLoadout(P, loadout) 0x18966A0 clears the record's slots and writes
//   the four back, each with its uses (base + ship upgrades).
#pragma once

#include "hellforge_mod.h"
#include "mod-kit/hmk.hpp"
#include "more_stratagem_slots.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
