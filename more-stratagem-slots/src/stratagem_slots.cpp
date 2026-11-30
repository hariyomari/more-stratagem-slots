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

/* ---- the game -------------------------------------------------------------------------------------------------- */

#define RVA_REFRESH 0x1895A20u
#define RVA_BUILD_PANEL 0x1893F30u
#define RVA_COMMIT 0x18966A0u
#define RVA_WIDGET_INIT 0x1892DB0u
#define RVA_WIDGET_SET_TYPE 0x1893600u
#define RVA_NODE_SET_POSITION 0x14476A0u
#define RVA_NODE_SET_PIVOT 0x144F160u
#define RVA_NODE_SET_ANCHOR 0x144F0D0u
#define RVA_NODE_ADD_CHILD 0x144C5C0u
#define RVA_NODE_SET_SIZE 0x1447160u
#define RVA_NODE_INIT 0x1446840u      /* UiNode_Init(node, kind): 1 a box of 272 bytes, 5 a filled rectangle of 280 */
#define RVA_FRAME_INIT 0x17909F0u     /* (frame, layer): the outline of a slot widget, a box of six images (2456 bytes) */
#define RVA_FRAME_LAYOUT 0x1791380u   /* (frame): sizes its images for the frame's size, thickness and side gap */
#define RVA_SPECIAL_MODE 0x11DF110u /* the refresh skips types 77 and 90 while this is true */
#define RVA_STRATAGEM_INFO 0x37CB600u /* StratagemInfo* [type] */
#define RVA_G_STRATAGEM_ROWS 0x348E3FCu /* u32: the info rows the game loaded (149). With mods' stratagems HellForge
                                         * writes the number of types there (the game's 150 and the mods') */
#define RVA_COOLDOWN_TABLE 0x135C312u /* lea r13, [the stratagem info table]: HellForge moves the table for stratagem
                                       * mods and patches this lea, so the table is read from it */
/* focus and picking */
#define RVA_HOVER 0x1894BC0u          /* (P, _, cursor off): per frame, which widget the cursor is over -> P + 55656 */
#define RVA_NAV 0x18950B0u            /* (P, input, _, nav on): directions and the click; 2/1 open the picker */
#define RVA_SET_FOCUS 0x1895770u      /* (P, index) */
#define RVA_SET_SLOT 0x189D050u       /* (card, slot, stable id): ignores slot >= 4 */
#define RVA_COMMIT_BROADCAST 0x189D120u /* LobbyCard_CommitAndBroadcast(card, -1): commits the card's slots into its record
                                       * (card + 126448) and sends the loadout to the other players, as after a pick */
#define RVA_OPEN_PICKER 0x146E9D0u    /* (screen): mode screen + 10264, target slot screen + 10268 = the focus */
#define RVA_CLOSE_PICKER 0x146F3B0u   /* (screen, _) */
#define RVA_PICKER_INPUT 0x146E0A0u   /* (screen, input): a pick in stratagem mode sets the slot, commits, advances */
#define RVA_SCREEN_CARDS 0x1466AE2u   /* lea rsi, [rdi + 0x53A78]: the screen's cards (0x1EE18 each, the local one first) */
#define RVA_STABLE_TO_TYPE 0x11F2490u
#define RVA_PLAY_SOUND 0x1327F50u     /* (_, sound id) */
#define RVA_INPUT_INDEX 0x585B80u     /* (action) -> index into the input state's 32-byte entries at +808 */
#define RVA_NAV_DIR 0x178E020u        /* (input) -> 1 to the equipment row, 2 back, 3 left, 4 right */
#define RVA_CURSOR_OVER 0x178F970u    /* (cursor, node, 0) */
#define RVA_APPLY_STATE 0x18932F0u    /* (widget): redraws from its state bits */
#define RVA_IS_HOVERED 0x1893550u     /* (widget): updates the hover bit from the cursor, returns it */
#define RVA_G_INPUT_MODE 0x347CF18u   /* pointer; +924372 the mouse is in use, +924373 the virtual cursor */
#define RVA_G_CURSOR 0x347CE38u       /* pointer; +1520 the cursor */
/* The game's limit of 16 */
#define RVA_AUGMENT 0xB4EEC0u         /* (record): the game's systems append their entries after the picks (linked
                                         types like Eagle Rearm, mission stratagems...), unchecked */
#define RVA_BROADCAST_COMMIT 0x189D24Du /* LobbyCard_CommitAndBroadcast: lea rcx, [rbx + 0x5B78]; call commit (a local copy
                                         * it then packs into lists of 16, unchecked); returns to RVA_BROADCAST_RETURN */
#define RVA_BROADCAST_RETURN 0x189D259u
#define RVA_LOAD_ASSETS 0x1364C00u    /* PlayerHistory_LoadLoadout(entry, stage, ack, peer, _): requests the packages of
                                       * the entry's list by type, keeps a copy at +0xA28 that the release walks */
#define RVA_ACTIVATE 0x66E6D0u        /* StratagemInput_ActivateMatch(_, peer, {type, slot}, where, _): uses that slot */
#define RVA_RESET 0x66EFD0u           /* PlayerHistory_ResetStratagems(_, peer u32, preset, _): the list's count to 0 */
#define RVA_LIST_OPEN 0x1835630u      /* HudStratagemList_SetOpen(hud, open): the in-mission list (held stratagem key) */
#define RVA_G_HISTORY 0x347CE50u      /* pointer: PlayerHistory, entries of 5776 bytes, their count at +184832 */
#define RVA_LOCAL_PEER_READ 0x189D231u /* mov rax, [game + RVA_G_NETWORK]; ...; mov rcx, [rax + 0xB398] */
#define RVA_G_NETWORK 0x347CEF0u      /* pointer; +0xB398 u64 the local player's id (PlayerHistory entries' +0) */
#define NETWORK_LOCAL_PEER 0xB398u
#define RVA_COPY_LOADOUT 0x1361F40u   /* PlayerHistory_CopyLoadout(_, out, peer) -> out: out[0] = found, out + 8 the
                                       * player's list as a record (the lobby takes the loadouts back after a mission) */
#define RVA_HISTORY 0x13620A0u        /* (_, peer, record, _): copies the record's entries into stack lists of 16,
                                         unchecked; more crash in 0x11E82D0 (ready-up, mission start) */
/* The page label: a text node of the game's own kind under the in-mission list's first row, set up the way the row
 * sets up its name (HudStratagemRow_Init 0x18358D0, at row + 8232) and given text the way the row update does */
#define RVA_LIST_UPDATE 0x1834A10u    /* HudStratagemList_Update(list, float, u32, float): every frame */
#define RVA_TEXT_INIT 0x143D390u      /* (node): a text node (kind 9) */
#define RVA_TEXT_FONT 0x11F7340u      /* (node, style, 1, 1, scale, 0): the list's names are style 3 at 1.0 */
#define RVA_NODE_LAYOUT 0x144E1A0u    /* (node): a text node measures its text (its size, for the pivot) */
#define RVA_TEXT_CHANGED 0x143DE70u   /* (node): its text changed */
#define RVA_TEXT_RELEASE 0x12ED700u   /* (_, cache): frees a text node's cache (node + 272), on a change of text */
#define RVA_NODE_SET_LAYER 0x14491F0u /* (node, u16): the names are 553 */
#define RVA_NODE_SET_ALPHA 0x1448AD0u /* (node, float) */
#define RVA_NODE_SET_COLOR 0x1448690u /* (node, float rgb[3]) */
#define RVA_NODE_SET_VISIBLE 0x14508E0u /* (node, u8): flag 0x10 */

/* Eagles (the game's rule): type 49 is Eagle Rearm, and an Eagle is a type whose linked type (info + 200) is 49. A
 * cooldown starting on an Eagle gives every other Eagle in the list the same end; one starting on Eagle Rearm also
 * refills their uses. */
#define RVA_COOLDOWN 0x135C2C0u       /* PlayerHistory_StartStratagemCooldown(history, peer, slot, set start, seconds) */
#define RVA_COOLDOWN_TIME 0x135C351u  /* mov rax, [game + RVA_G_CLOCK]; mov rcx, [rax + 0x18] */
#define RVA_G_CLOCK 0x3326348u        /* pointer; +0x18 u64 the game's clock in microseconds */
#define RVA_COOLDOWN_SYSTEMS 0xB9A6D0u /* PlayerHistory_SetStratagemCooldown(peer, slot, set start, seconds): the same
                                       * for every PlayerHistory system (a network message, type 28's) */
#define RVA_EAGLES_SPENT 0x66E580u    /* PlayerHistory_AllEagleUsesExhausted(_, player u32) -> 1: no Eagle in the list
                                       * has uses left; an Eagle's use then starts Eagle Rearm by itself */
#define RVA_EAGLES_USED 0x66D650u     /* Loadout_HasSpentEagleUses(_, list) -> 1: an Eagle in the list is below its
                                       * full uses */
#define RVA_ARMED_QUERY 0x69FC60u     /* (list, peer, row) -> 1: a record {+16 peer, +24 row, +1 0} of the system at
                                       * [game + RVA_G_ARMED] names that row; the HUD row then shows state 2. The row
                                       * is a list index (the stratagem in hand, and perhaps thrown), not a type */
#define RVA_G_ARMED 0x3326D98u        /* pointer; +28 u32 count, +96 records of 40 bytes */

/* Parking (see "parking"): what the game asks about a list entry before it shows or takes it */
#define RVA_AVAILABLE 0x66C920u       /* (stratagems, list, row) -> 1: the entry can be used where the player is now (an
                                       * objective's stratagem only in its objective's area, Eagle Rearm only with a
                                       * spent Eagle...). Reads the entry's type and the list's player id (+0x9E8); the
                                       * HUD row hides an entry without it (HudStratagemRow_Update, 0x183764B) and the
                                       * input skips it (0x66C880) */
#define RVA_STRATAGEMS_READ 0x66D8F1u /* mov rsi, [game + RVA_G_STRATAGEMS] */
#define RVA_G_STRATAGEMS 0x33266D0u   /* pointer: what RVA_AVAILABLE takes first */

/* Following the stratagem in hand (see "the stratagem in hand"): where the game keeps a list row past the frame */
#define RVA_HAND_SET 0x6A3560u        /* (_, ball, {type, row, player}): a stratagem goes in hand. Its record (40 bytes,
                                       * at the in-hand system's +96) gets the type +8, the peer +16 and the row +24;
                                       * the record's twin (76 bytes, at the system's +80) the type +0, the row +4 and
                                       * the player's u32 id +8. The row is what RVA_ARMED_QUERY and the input's check
                                       * (0x66D200) compare a list row with */
#define RVA_HAND_SET_TWIN 0x6A35E7u   /* imul rsi, r14, 76; add rsi, [rdi + 80] */
#define RVA_HAND_SET_ROW 0x6A3655u    /* mov rcx, [rdi + 96]; ...; mov eax, [r12 + 4]; mov [rbx + rcx + 24], eax */
#define RVA_HAND_SET_TYPE 0x6A3682u   /* mov rcx, [rdi + 96]; ...; mov eax, [r12]; mov [rbx + rcx + 8], eax */
#define RVA_HAND_SET_FIELDS 0x6A36AEu /* movsd xmm0, [r12]; ...; movsd [rsi], xmm0; mov eax, [r12 + 8]; mov [rsi + 8], eax */
#define RVA_BALL_ENDED 0x66EE10u      /* (_, player u32, {type, row, player}): a thrown stratagem ended without being
                                       * activated. Reads the type of the list's entry `row`, stamps the time on that
                                       * entry (+0x28: the HUD row then shows state 6 for 2 s) and sends the row */

/* The code every slot count needs: the mission's list and its pages, the page label's nodes, the page sound. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kCode[] = {
    { RVA_NODE_SET_POSITION, "48 89 5C 24 18 48 89 6C 24 20 48 89 54 24 10 56 57 41 57 48 83 EC 20 F3", "node position" },
    { RVA_NODE_SET_PIVOT, "48 83 EC 28 F3 0F 10 41 2C 4C 8B C9 48 89 54 24 30 0F 2E 44 24 30 7A 10", "node pivot" },
    { RVA_NODE_SET_ANCHOR, "48 83 EC 28 F3 0F 10 41 3C 4C 8B C9 48 89 54 24 30 0F 2E 44 24 30 7A 10", "node anchor" },
    { RVA_NODE_ADD_CHILD, "40 53 48 83 EC 20 4C 8B CA 48 8B D9 48 8B 91 E0 00 00 00 48 85 D2 74 54", "node add child" },
    { RVA_PLAY_SOUND, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 8B DA", "play sound" },
    { RVA_AUGMENT, "48 89 5C 24 18 55 56 41 56 48 81 EC 60 06 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4", "loadout additions" },
    { RVA_HISTORY, "48 8B C4 48 89 58 08 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 D8 F5 FF FF 48 81 EC 80 0B 00 00",
      "player history" },
    { RVA_LOAD_ASSETS, "40 55 56 41 57 48 83 EC 30 48 8B F1 4C 89 4C 24 28 45 84 C0 4C 89 74 24 60 48 8D 0D",
      "player history load" },
    { RVA_ACTIVATE, "40 55 53 41 54 41 55 41 56 48 8D 6C 24 D1 48 81 EC D0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 "
      "89 45 FF 4C 8B 15 56 E7 E0 02", "stratagem activation" },
    { RVA_RESET, "48 89 5C 24 20 48 89 4C 24 08 55 56 57 41 54 41 55 48 83 EC 20 3B 15", "player history reset" },
    { RVA_LIST_OPEN, "48 8B C4 56 57 48 83 EC 68 0F B6 F2 48 8B F9 38 91 10 77 03 00 0F 84", "stratagem list open" },
    { RVA_LOCAL_PEER_READ, "48 8B 05 B8 FC BD 01 48 8D 95 F0 02 00 00 48 8B 88 98 B3 00 00", "local player id" },
    { RVA_COPY_LOADOUT, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 66 0F 6F 05 ?? ?? "
      "?? ?? 48 8D 8A 50 01 00 00 48 8B 35 E0 AE 11 02", "player history copy" },
    { RVA_COOLDOWN_TABLE, "4C 8D 2D ?? ?? ?? ?? 48 C1 E7 04", "stratagem cooldown's info table" },
};
#define CODE_COUNT (sizeof kCode / sizeof kCode[0])

/* The loadout screen's code: only for the extra slots. It is checked at the start whatever the count, and hooked once
 * the count first goes above 4; until then the loadout screen is the game's own. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kLoadoutCode[] = {
    { RVA_REFRESH, "40 55 56 41 54 41 55 48 8D AC 24 78 F0 FF FF B8 88 10 00 00 E8 ?? ?? ?? ?? 48 2B E0", "refresh" },
    { RVA_BUILD_PANEL, "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 18 55 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0", "build panel" },
    { RVA_COMMIT, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 81 EC 50 0A 00 00 48 8B 05 ?? ?? ?? ?? 48 33", "commit" },
    { RVA_WIDGET_INIT, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 55 41 56 41 57 48 8B EC 48", "slot widget init" },
    { RVA_WIDGET_SET_TYPE, "48 89 5C 24 08 57 48 83 EC 20 8B FA 48 8D 99 80 03 00 00 89 B9 8C 12 00", "slot widget set type" },
    { RVA_NODE_SET_SIZE, "48 89 5C 24 18 48 89 6C 24 20 48 89 54 24 10 56 57 41 57 48 83 EC 20 F3", "node size" },
    { RVA_SPECIAL_MODE, "40 53 48 81 EC 50 08 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4", "special mode" },
    { RVA_HOVER, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 41 0F B6 E8 48 8D 99 F8", "hover" },
    { RVA_NAV, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B EA 48 8B F9 45 84", "navigation" },
    { RVA_SET_FOCUS, "48 89 5C 24 08 57 48 83 EC 20 8B 81 6C D9 00 00 48 8B F9 8B DA 3B C2 0F 84", "set focus" },
    { RVA_SET_SLOT, "83 FA 04 0F 83 BC 00 00 00 48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 41 8B D8 8B", "set slot" },
    { RVA_OPEN_PICKER, "40 57 48 81 EC A0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 70 80 B9 08 28", "open picker" },
    { RVA_CLOSE_PICKER, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 0F B6", "close picker" },
    { RVA_PICKER_INPUT, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 55 41 56 41 57 48 83 EC 50 48 8B F9 48 8B EA", "picker input" },
    { RVA_STABLE_TO_TYPE, "85 C9 74 65 BA 01 00 00 00 4C 8D 0D ?? ?? ?? ?? 44 8B C2 4D 8B D1", "stable id to type" },
    { RVA_INPUT_INDEX, "83 F9 0C 77 1D 4C 8D 05 ?? ?? ?? ?? 8B C1 41 8B 94 80", "input index" },
    { RVA_NAV_DIR, "40 53 48 83 EC 20 48 8B D9 48 B9 00 00 00 00 04 00 00 00 E8", "navigation direction" },
    { RVA_CURSOR_OVER, "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 0D ?? ?? ?? ?? 48 8B", "cursor over" },
    { RVA_APPLY_STATE, "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 50 48 8B 05 ?? ?? ?? ?? 48 33", "slot widget state" },
    { RVA_IS_HOVERED, "40 53 48 83 EC 20 48 8B D9 0F B7 89 88 12 00 00 0F B6 C1 C0 E8 02 A8 01", "slot widget hovered" },
    { RVA_BROADCAST_COMMIT, "48 8D 8B 78 5B 00 00 E8 47 94 FF FF 48 8B 93 F0 ED 01 00", "lobby broadcast's commit" },
    { RVA_SCREEN_CARDS, "48 8D B7 ?? ?? ?? ??", "loadout screen's cards" },
};
#define LOADOUT_CODE_COUNT (sizeof kLoadoutCode / sizeof kLoadoutCode[0])

/* The card's commit and send: without it a card's record is not cut to a lower count until the player picks a
 * stratagem. */
static const char kCommitBroadcastCode[] = "40 55 53 57 41 56 48 8D AC 24 08 F3 FF FF 48 81 EC F8 0D 00 00 48 8B 05 ?? ?? ?? ?? "
                                           "48 33 C4";

/* The page label's code: without it the pages still work, with no label. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kLabelCode[] = {
    { RVA_LIST_UPDATE, "40 53 55 56 57 41 56 48 81 EC C0 00 00 00 44 3B 05 ?? ?? ?? ?? 41 8B D8", "stratagem list update" },
    { RVA_TEXT_INIT, "48 89 5C 24 08 57 48 83 EC 20 BA 09 00 00 00 48 8B D9 E8 ?? ?? ?? ?? 33 FF C7 83 18 01 00 00 FF FF "
      "FF FF", "text node init" },
    { RVA_TEXT_FONT, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 30 8B F2 4C 8D 35", "text font" },
    { RVA_NODE_LAYOUT, "40 53 48 83 EC 70 48 8B D9 8B 09 8B C1 C1 E8 12 83 E0 0F 83 F8 0B", "node layout" },
    { RVA_TEXT_CHANGED, "48 83 EC 28 8B 91 B8 00 00 00 4C 8B C9 8B C2 83 C8 02 89 81 B8 00 00 00", "text changed" },
    { RVA_TEXT_RELEASE, "4C 8B 0D ?? ?? ?? ?? 41 8B 89 10 80 03 00 85 C9 0F 84", "text cache release" },
    { RVA_NODE_SET_LAYER, "48 83 EC 28 4C 8B C9 66 39 91 BC 00 00 00 75 07 32 C0", "node layer" },
    { RVA_NODE_SET_ALPHA, "40 57 48 83 EC 20 F3 0F 10 41 44 48 8B F9 0F 2E C1", "node alpha" },
    { RVA_NODE_SET_COLOR, "48 89 5C 24 10 48 89 6C 24 18 56 57 41 57 48 83 EC 20 F3 0F 10 41 48 48 8B F2 0F 2E 02",
      "node colour" },
    { RVA_NODE_SET_VISIBLE, "48 83 EC 28 44 8B 01 4C 8B D1 41 8B C0 45 8B C8 83 E0 EF 41 83 C9 10 84 D2", "node visible" },
};
#define LABEL_CODE_COUNT (sizeof kLabelCode / sizeof kLabelCode[0])

/* The fold strip's code (with the label's, whose text node it uses): without it every row always shows. */
static const char kNodeInitCode[] = "48 89 5C 24 10 57 48 83 EC 20 0F 28 05 ?? ?? ?? ?? 33 FF 4C 8B 05 ?? ?? ?? ?? 48 8B D9 0F "
                                    "11 41";
/* ... and its outline's: without it the strip has none. */
static const char kFrameInitCode[] = "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 "
                                     "28 0F 28 05 ?? ?? ?? ?? 8B F2 0F 28 C8 C7 81 80 09 00 00";
static const char kFrameLayoutCode[] = "48 89 5C 24 18 55 56 57 48 83 EC 20 F3 0F 10 91 80 09 00 00 48 8B E9 48 8B 41 0C 0F "
                                       "28 CA F3 0F 58 CA 48 89 44 24 48";

/* The Eagles' code: without it the pages still work, and Eagle Rearm reaches only the page shown. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kEagleCode[] = {
    { RVA_COOLDOWN, "40 53 41 54 41 57 48 83 EC 40 48 8B D9 45 8B E0 33 C9 4C 8B FA 44 8B 93 00 D2 02 00",
      "stratagem cooldown" },
    { RVA_COOLDOWN_TIME, "48 8B 05 F0 9F FC 01 48 8B 48 18 48 89 8C 1F D0 01 00 00", "stratagem cooldown's clock" },
    { RVA_COOLDOWN_SYSTEMS, "48 8B C4 44 88 40 18 89 50 10 56 41 54 41 55 48 81 EC C0 00 00 00 48 8B 35",
      "stratagem cooldown (systems)" },
    { RVA_EAGLES_SPENT, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 3B 15",
      "Eagle uses spent" },
    { RVA_EAGLES_USED, "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 20 33 DB 48 8B F2 39 9A 88 07 00 00",
      "Eagle uses below full" },
    { RVA_ARMED_QUERY, "48 8B 05 31 71 C8 02 45 33 C9 44 8B 50 1C 45 85 D2 74 2F 4C 8B 58 60", "stratagem in hand by row" },
};
#define EAGLE_CODE_COUNT (sizeof kEagleCode / sizeof kEagleCode[0])

/* Parking's code: without it (or without the label's and the Eagles', which it uses) nothing is parked. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kParkCode[] = {
    { RVA_AVAILABLE, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 54 41 55 41 56 41 57 48 83 EC 70 48 8B 05 ?? ?? "
      "?? ?? 48 33 C4 48 89 44 24 60 41 8B C0 45 33", "stratagem available" },
    { RVA_STRATAGEMS_READ, "48 8B 35 D8 8D CB 02 45 33 F6 3B 15", "stratagem input's system" },
};
#define PARK_CODE_COUNT (sizeof kParkCode / sizeof kParkCode[0])

/* The in-hand record's layout, as the game's setter writes it: without it (or without the Eagles' code, which finds the
 * records) the pages can't follow a stratagem in hand, and are locked while one is being activated instead. */
static const struct { uint32_t rva; const char* pattern; const char* name; } kHandCode[] = {
    { RVA_HAND_SET, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 20 48 8B 3D",
      "stratagem in hand" },
    { RVA_HAND_SET_TWIN, "49 6B F6 4C 48 03 77 50 E8", "stratagem in hand's twin record" },
    { RVA_HAND_SET_ROW, "48 8B 4F 60 BA ?? ?? ?? ?? 41 8B 44 24 04 89 44 0B 18", "stratagem in hand's row" },
    { RVA_HAND_SET_TYPE, "48 8B 4F 60 BA ?? ?? ?? ?? 41 8B 04 24 89 44 0B 08", "stratagem in hand's type" },
    { RVA_HAND_SET_FIELDS, "F2 41 0F 10 04 24 48 8B 5C 24 40 48 8B 6C 24 48 48 8B 7C 24 58 F2 0F 11 06 41 8B 44 24 08 89 46 "
      "08", "stratagem in hand's twin fields" },
};
#define HAND_CODE_COUNT (sizeof kHandCode / sizeof kHandCode[0])

/* Without it a thrown stratagem that ends without being activated, after a page change, marks the wrong row for 2 s. */
static const char kBallEndedCode[] = "41 56 48 83 EC 50 3B 15 ?? ?? ?? ?? 4D 8B F0 4C 8B 15 ?? ?? ?? ?? 0F 84 8C 01 00 00 45 "
                                     "8B 4A 60 45 8B 5A 68";

/* The panel */
#define PANEL_SLOTS 36544u       /* the game's 4 slot widgets */
#define PANEL_SHOWN 55648u       /* u64: the loadout record the panel shows */
#define PANEL_EXPANDED 55672u    /* u8 */
#define PANEL_FOCUS 55660u       /* u32 focus index: 0-3 stratagems, 4 booster, 5-11 equipment, -1 none */
#define PANEL_PREV_FOCUS 55664u
#define PANEL_BOOSTER 35576u     /* the booster box node, at (-35, 30) */
#define BOOSTER_X -35.0f
#define NODE_SIZE_X 12u          /* floats: a node's size */
#define NODE_SIZE_Y 16u
#define PANEL_HEIGHT 140.0f      /* the panel's height as the game sets it, 113 more when expanded */
#define PANEL_HEIGHT_EXPANDED 113.0f
#define NODE_CONTEXT 248u        /* u64: the UI context a node takes when initialised */
#define WIDGET_SIZE 0x12A8u
#define WIDGET_STATE 0x1288u     /* u16 state bits */
#define STATE_HOVER 1u
#define STATE_FOCUS 2u
#define STATE_LOCKED 4u
#define WIDGET_TYPE 0x128Cu      /* u32 stratagem type */

/* The card and the loadout screen */
#define CARD_PANEL 23416u
#define CARD_RECORD 126448u         /* u64: the card's loadout record, which LobbyCard_CommitAndBroadcast commits into */
#define SCREEN_PICKER_MODE 10264u   /* 10: stratagems */
#define SCREEN_PICKER_SLOT 10268u
#define CARD_MODE 112664u           /* 0: the loadout panel (1: another view) */
#define LEA_DISPLACEMENT 3u         /* a lea's 32-bit displacement after its REX, opcode and ModRM bytes */
#define PICKER_STRATAGEMS 10u
#define PICKER_BOOSTERS 5u          /* the picker's close (0x146F3B0) sets the mode back to 0 */
#define MODE_MOUSE 924372u
#define MODE_VIRTUAL_CURSOR 924373u
#define CURSOR 1520u
#define INPUT_ENTRIES 808u
#define ACTION_SELECT 0xA00000000ull
#define NAV_TO_EQUIPMENT 1
#define NAV_LEFT 3
#define NAV_RIGHT 4
#define NAV_MOVED 3u             /* HandleNav's results */
#define NAV_OPEN_CLICK 2u
#define NAV_LEAVE_LEFT 4u
#define NAV_LEAVE_RIGHT 5u
#define NAV_DOWN 2
#define SOUND_MOVE 3716460101u
#define SOUND_SELECT 2736588357u
#define SOUND_PICKED 2541040657u /* the stratagem picker's, as it closes after a pick that filled the slots
                                  * (LoadoutScreen_PickerConfirm 0x146E0A0; its back button plays it too) */
#define COMMIT_TYPES 0xA14Cu     /* where the commit reads the four types: PANEL_SLOTS + WIDGET_TYPE */
#define SLOT_PITCH 85.0f         /* 80 px widget + 5 px gap, as the game lays out its four */
#define SLOT_ORIGIN 30.0f
#define SLOT_INSET 5.0f          /* a slot widget draws 70 x 70, this far inside its 80 x 80 */
#define PER_ROW 4u               /* slots a row, as the game's own */

/* The fold strip (see "the fold strip"): a box, with a filled rectangle, a text and an outline in it, made the way the
 * game makes a slot widget's background (SlotWidget_Init 0x1892DB0: kind 5, its field at +272 set to -1, layer 12,
 * colour 0.141), the card's header text (LoadoutCard_BuildPanel: layer 14, colour 0.694) and a slot widget's outline
 * (the frame at widget + 1944: as large as the widget, so 5 px outside the background; layer 15; 2 px thick and 0.4
 * grey, 3 px and white or yellow on a hovered or focused slot; each side has a gap of 16 px in its middle). */
#define NODE_KIND_BOX 1u
#define NODE_KIND_FILL 5u
#define NODE_FLAGS 0u            /* u32: flag 4 is set while the node waits for its layout (the game's hover test skips it) */
#define NODE_UNPLACED 4u
#define FILL_IMAGE 272u          /* u32: -1, no image */
#define FRAME_BYTES 2456u        /* the game's frame: its box, six images and where they go */

#define FRAME_THICKNESS 2432u    /* float: how thick its lines are */
#define FRAME_SIDE_GAP 2436u     /* float: the gap in the middle of its left and right sides */
#define STRIP_FILL 272u          /* the strip's memory: the box, the rectangle, the text, the frame */
#define STRIP_TEXT (STRIP_FILL + 280u)
#define STRIP_FRAME (STRIP_TEXT + TEXT_NODE_SIZE)
#define STRIP_BYTES (STRIP_FRAME + FRAME_BYTES)
#define STRIP_FILL_WIDTH (3.0f * SLOT_PITCH + 70.0f) /* from the first slot's drawn left edge to the fourth's right */
#define STRIP_FILL_HEIGHT 20.0f
#define STRIP_WIDTH (STRIP_FILL_WIDTH + 2.0f * SLOT_INSET)   /* the box and the frame: as a slot's, 5 px outside */
#define STRIP_HEIGHT (STRIP_FILL_HEIGHT + 2.0f * SLOT_INSET)
#define STRIP_SIDE_GAP 6.0f      /* a slot's 16 px in 80, for the strip's 30 */
#define STRIP_STEP 35.0f         /* how far the strip moves the rows up: its height and the 5 px between two slots */
#define FOLD_SECONDS 0.15f       /* how long the rows take to open and to close (collapse_animate) */
#define STRIP_DROP 20.0f         /* how far the strip slides down as it goes out of use */
/* The count control (see "the count control"): a bar as wide as the strip, under it, of three outlined boxes 5 apart
 * (as slots are): "-", the count, "+". Each box: a box node, a filled rectangle, a text and a frame. */
#define CTL_BTN 50.0f            /* the - and + boxes' width */
#define CTL_STEP 35.0f           /* how far it moves the strip and the rows up */
#define CTL_PART_FILL 272u
#define CTL_PART_TEXT (CTL_PART_FILL + 280u)
#define CTL_PART_FRAME (CTL_PART_TEXT + TEXT_NODE_SIZE)
#define CTL_PART_BYTES (CTL_PART_FRAME + FRAME_BYTES)
#define CTL_PART(i) (272u + (uint32_t)(i) * CTL_PART_BYTES) /* after the bar's own box */
#define CTL_BYTES CTL_PART(3)
#define CTL_MINUS_PART 0
#define CTL_COUNT_PART 1
#define CTL_PLUS_PART 2
#define CTL_EDIT_MS 1500u        /* typing: the number goes in this long after its last digit (or at its second) */
#define LAYER_CARD_FILL 12u
#define LAYER_CARD_TEXT 14u
#define LAYER_CARD_FRAME 15u

/* The loadout record */
#define LOADOUT_SLOTS 0x188u
#define LOADOUT_SLOT 0x30u
#define LOADOUT_COUNT 0x788u
#define LOADOUT_MAX 32u
#define LOADOUT_SIZE 2544u       /* the screen keeps its records 2544 bytes apart; the commit reads up to +0x9E8 */

#define INFO_VANILLA 150u        /* the types of the game's own info table (0..149) */
#define INFO_MOVED 198u          /* the least a table moved by HellForge holds: the game's 150 and room for 48 more */
#define INFO_FLAGS 128u          /* the refresh shows a type only with bit 2 set here */

#define GAME_SLOTS 4u
/* The game holds the in-mission list in lists of 16, unchecked (research/audit-findings.md), and adds its own entries
 * to the picks (mission stratagems in front, linked ones like Eagle Rearm after). So the list never gets more than 16:
 * past that the picks go in pages that take turns in it (see "pages"). The record holds 32 in all, picks and the
 * game's additions, and nothing in the game checks that: 20 picks leave room for 12 additions (the mission group up to
 * 6, linked types, boosters' and the mission's). */
#define MAX_SLOTS 20u
#define MAX_EXTRA (MAX_SLOTS - GAME_SLOTS)
#define GAME_LIST_MAX 16u        /* entries the game's lists hold: picks plus its own additions */
#define LIST_SPARE 2u            /* rows a page leaves free for what the mission grants later (its appends clamp at 16) */
#define MIN_PAGE 4u              /* fewer picks a page than this: no pages, the guard trims */
#define PARK_FROM 8u             /* this many entries of the game's at ready-up, in a loadout that needs pages: those
                                  * the player can't use yet are parked (see "parking"). A mission of the game's own
                                  * has had 4 or 5; HellForge's level 11 (two missions in one) 11 */
#define PARK_EVERY_MS 100u       /* how often the parked entries are asked about */
#define MAX_PANELS 16u

/* PlayerHistory: one entry per player, the in-mission list at +56 (the record's layout) */
#define HISTORY_COUNT 184832u
#define HISTORY_STRIDE 5776u
#define HISTORY_LIST 56u
#define HISTORY_MAX 32u
#define HUD_LIST_OPEN 227088u    /* u8, what SetOpen sets */
#define HUD_ROW0 272u            /* the list's 16 rows (14176 bytes each); row 0 shows entry 0, at the top */

/* UI nodes (the label) */
#define NODE_FIRST_CHILD 224u    /* u64; the children are linked by NODE_NEXT, in address order */
#define NODE_NEXT 232u
#define NODE_PARENT 240u
#define TEXT_NODE_SIZE 1152u     /* the row's name node: row + 8232 to row + 9384 */
#define TEXT_CACHE 272u          /* u64 */
#define TEXT_BUFFER 284u         /* UTF-8, 805 bytes; the game writes at most 804 */
#define TEXT_MAX 804u
#define TEXT_STYLE_ROW 3u
#define LAYER_ROW_TEXT 553u

typedef void (*RefreshFn)(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force);
typedef uint32_t (*BuildPanelFn)(uint8_t* panel);
typedef void* (*CommitFn)(uint8_t* panel, uint8_t* loadout);
typedef uint64_t (*WidgetInitFn)(uint8_t* widget, uint64_t unused, uint8_t small);
typedef uint64_t (*WidgetSetTypeFn)(uint8_t* widget, uint32_t type);
typedef void (*NodeVec2Fn)(uint8_t* node, uint64_t xy);
typedef void (*NodeInitFn)(uint8_t* node, uint32_t kind);
typedef void (*FrameInitFn)(uint8_t* frame, uint16_t layer);
typedef uint64_t (*NodeAddChildFn)(uint8_t* parent, uint8_t* child, uint64_t unused);
typedef uint8_t (*SpecialModeFn)(void);
typedef uint64_t (*HoverFn)(uint8_t* panel, uint64_t unused, uint8_t cursor_off);
typedef uint64_t (*NavFn)(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t nav_on);
typedef uint64_t (*SetFocusFn)(uint8_t* panel, uint32_t index);
typedef void (*SetSlotFn)(uint8_t* card, uint32_t slot, uint32_t stable);
typedef uint64_t (*CommitBroadcastFn)(uint8_t* card, int64_t target);
typedef double (*OpenPickerFn)(uint8_t* screen, uint64_t unused);
typedef uint64_t (*ClosePickerFn)(uint8_t* screen, uint64_t unused);
typedef uint8_t (*PickerInputFn)(uint8_t* screen, uint64_t input);
typedef uint32_t (*StableToTypeFn)(uint32_t stable);
typedef void (*PlaySoundFn)(uint64_t unused, uint32_t sound);
typedef uint32_t (*InputIndexFn)(uint64_t action);
typedef int32_t (*NavDirFn)(uint8_t* input);
typedef uint8_t (*CursorOverFn)(uint8_t* cursor, uint8_t* node, uint64_t zero);
typedef void (*ApplyStateFn)(uint8_t* widget);
typedef uint8_t (*IsHoveredFn)(uint8_t* widget);
typedef void (*AugmentFn)(uint8_t* record);
typedef void (*LoadAssetsFn)(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra);
typedef uint64_t (*ActivateFn)(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag);
typedef uint64_t (*ResetFn)(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group);
typedef void (*ListOpenFn)(uint8_t* hud, uint8_t open);
typedef uint8_t* (*CopyLoadoutFn)(uint64_t unused, uint8_t* out, uint64_t peer);
typedef void (*ListUpdateFn)(uint8_t* list, float a, uint32_t b, float c);
typedef void (*NodeFn)(uint8_t* node);
typedef void (*TextFontFn)(uint8_t* node, uint32_t style, uint32_t a, uint32_t b, float scale, uint8_t flag);
typedef void (*TextReleaseFn)(uint64_t unused, uint64_t cache);
typedef uint8_t (*NodeSetLayerFn)(uint8_t* node, uint16_t layer);
typedef void (*NodeSetAlphaFn)(uint8_t* node, float alpha);
typedef void (*NodeSetColorFn)(uint8_t* node, const float* rgb);
typedef void (*NodeSetVisibleFn)(uint8_t* node, uint8_t visible);
typedef void (*CooldownFn)(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t set_start, float seconds);
typedef void (*CooldownSystemsFn)(uint64_t peer, uint32_t slot, uint8_t set_start, float seconds);
typedef uint8_t (*EaglesSpentFn)(uint8_t* unused, uint32_t player);
typedef uint8_t (*EaglesUsedFn)(uint8_t* unused, uint8_t* list);
typedef uint8_t (*AvailableFn)(const uint8_t* stratagems, const uint8_t* list, uint32_t row);
typedef void (*BallEndedFn)(uint64_t unused, uint32_t player, uint32_t* ball);

/* ---- state ------------------------------------------------------------------------------------------------------- */

typedef struct
{
    uint8_t* panel;
    uint8_t* widgets; /* MAX_EXTRA widgets of WIDGET_SIZE, all built; the first `extra` show */
    uint32_t extra;   /* the extra slots it shows: the count in force (Recount follows it while the card is up) */
    uint32_t rows;    /* ... and their rows under the game's four */
    uint32_t build_extra; /* the count when BuildPanel last built it (0: the card stays the game's until its next build) */
    int built;        /* initialised and linked under the panel since its last build */
    int failed;       /* not linked: see BuildExtras */
    int focus;        /* the focused extra slot, or -1 */
    int hover;        /* the extra slot under the mouse, or -1 */
    int pick_row;     /* PlaceSlots: the row the picker shows, or -1 */
    uint8_t* strip;   /* the fold strip's nodes (STRIP_BYTES, after the MAX_EXTRA widgets) */
    int strip_built;  /* ... made and linked under the panel since its last build */
    int strip_ok;     /* ... and in use: the card has collapse_rows rows or more (StripWanted) */
    float strip_pos;  /* how far the strip is in, 0 to 1 (before easing): it slides down and fades when out of use */
    LONGLONG strip_tick; /* ... and its last step; 0 while it is not moving */
    uint8_t* ctl;     /* the count control's nodes (CTL_BYTES, after the strip) */
    int ctl_ok;       /* ... made and linked */
    int ctl_shown;    /* ... shown at the last layout (CtlShown then) */
    int ctl_hover;    /* the cursor is over its - (CTL_MINUS_PART), count or + part, or -1 */
    int ctl_looks[3]; /* CtlDraw: each part's colours now, or -1 */
    int synced;       /* SyncState ran since its build (the first one puts the strip in place at once) */
    int folded;       /* its rows under the game's four are hidden (its strip folds them): from its build, and when its
                       * strip comes back into use */
    int click_was;    /* another player's card: the left button was down at its last hover (its strip's click) */
    int strip_focus;  /* the strip has the focus (and no extra slot has) */
    int strip_hover;  /* the cursor is over the strip */
    uint32_t strip_column; /* the column the focus came down to the strip from, and goes back up to */
    int strip_look;   /* StripDraw: the colours it has (0 plain, 1 hovered, 2 focused), or -1 */
    float fold_pos;   /* how far the rows under the game's four are open, 0 to 1 (before easing): it follows the fold */
    LONGLONG fold_tick; /* ... and its last step, by QueryPerformanceCounter; 0 while it is not moving */
    uint32_t remote_seen; /* RemoteCards: the last message count its extra slots were filled at */
} Panel;

static const HfApi* hf;
static HfMod* self;
static uintptr_t game;
static uint32_t g_slots = 8, g_extra = 4; /* the count in force: the next loadout card built takes it */
static int g_fold_set = 1;        /* collapse: loadouts of many rows have the fold strip */
static uint32_t g_fold_rows = 2;  /* collapse_rows: ... those of this many rows or more */
static int g_fold_animate = 1;    /* collapse_animate: the rows open and close over FOLD_SECONDS, not at once */
static int g_fold_on;             /* the strip's code matched (a card gets a strip by the settings at its build) */
static int g_frame_on;            /* ... and its outline's */

static RefreshFn g_refresh;
static BuildPanelFn g_build_panel;
static CommitFn g_commit;
static WidgetInitFn widget_init;
static WidgetSetTypeFn widget_set_type;
static NodeVec2Fn node_set_position, node_set_pivot, node_set_anchor;
static NodeAddChildFn node_add_child;
static NodeVec2Fn node_set_size;
static NodeInitFn node_init;
static FrameInitFn frame_init;
static SpecialModeFn special_mode;
static CommitBroadcastFn commit_broadcast; /* NULL: its code did not match */
static int g_loadout_code;        /* the loadout screen's code matched: the count can go above 4 */
static int g_loadout_hooked;      /* ... and its hooks are in */
static int g_late_hooks;          /* they went in after the first loadout screen may have been built */
static HoverFn g_hover;
static NavFn g_nav;
static SetFocusFn g_set_focus;
static SetSlotFn g_set_slot;
static OpenPickerFn g_open_picker;
static ClosePickerFn g_close_picker;
static PickerInputFn g_picker_input;
static StableToTypeFn stable_to_type;
static PlaySoundFn play_sound;
static InputIndexFn input_index;
static NavDirFn nav_dir;
static CursorOverFn cursor_over;
static ApplyStateFn apply_state;
static IsHoveredFn is_hovered;
static AugmentFn g_augment;
static LoadAssetsFn g_load_assets;
static ActivateFn g_activate;
static ResetFn g_reset;
static ListOpenFn g_list_open;
static CopyLoadoutFn g_copy_loadout;
static ListUpdateFn g_list_update;
static NodeFn text_init, node_layout, text_changed, frame_layout;
static TextFontFn text_font;
static TextReleaseFn text_release;
static NodeSetLayerFn node_set_layer;
static NodeSetAlphaFn node_set_alpha;
static NodeSetColorFn node_set_color;
static NodeSetVisibleFn node_set_visible;
static CooldownFn g_cooldown;
static CooldownSystemsFn g_cooldown_systems;
static EaglesSpentFn g_eagles_spent;
static EaglesUsedFn g_eagles_used;
static int g_eagles_ok;           /* the Eagles' code matched and is hooked */
static AvailableFn g_available;
static int g_park_ok;             /* parking's code matched (and the label's hook and the Eagles' are there) */
static int g_activating_local;    /* inside the game's activation of a local player's stratagem */
static uint32_t g_key_prev = 'Q', g_key_next = 'E'; /* virtual-key codes */
static int g_wheel_on = 1;        /* page_wheel: the mouse wheel changes pages too */
static int g_wheel_invert;        /* page_wheel_invert: wheel up is the previous page, not the next */
static int g_page_lock;           /* page_lock: no page change while a stratagem of the page is called in or in hand */
static int g_follow_ok;           /* the in-hand record's code matched (and the Eagles' is there): the pages can follow
                                   * a stratagem in hand */
static BallEndedFn g_ball_ended;
static uint32_t g_local_player;   /* the local player's u32 id, as the in-hand record's twin holds it (0: not seen yet) */
static int g_page_added = 1;      /* page_added: loadout stratagems other mods add to the list go in the pages too */
static int g_page_rearm = 1;      /* page_rearm: Eagle Rearm shows on every page, not only on those that hold an Eagle */
static volatile LONG64 g_list_seen; /* GetTickCount64 when the list's update last saw it open */

/* PickerInput's call in progress (its screen), and whether it set a slot (a pick, not the back button) */
static uint8_t* g_picking_screen;
static int g_picked;

static Panel g_panels[MAX_PANELS];
static uint32_t g_panel_count, g_evict_next;

/* The commit computes uses from the four types at COMMIT_TYPES; a buffer shaped like a panel lets it do that for the
 * extra slots too, into a scratch copy of the record. */
static uint8_t g_fake_panel[COMMIT_TYPES + GAME_SLOTS * WIDGET_SIZE];
static uint8_t g_scratch[LOADOUT_SIZE];
static uint8_t g_saved[MAX_EXTRA * LOADOUT_SLOT]; /* Commit: the record's extra entries from before the game's wipe */

/* Log lines per kind, so a session's log shows the first few of each without filling up. */
enum { LOG_BUILD, LOG_REFRESH, LOG_COMMIT, LOG_PICK, LOG_GUARD, LOG_PAGE, LOG_LABEL, LOG_COPY, LOG_EAGLE, LOG_ROWS,
       LOG_WHEEL, LOG_PARK, LOG_HAND, LOG_HUD, LOG_REARM, LOG_FOLD, LOG_REMOTE, LOG_SETTINGS, LOG_TRIM, LOG_KINDS };
static uint32_t g_logged[LOG_KINDS];
static const uint32_t kLogLimit[LOG_KINDS] = { 16, 16, 40, 60, 40, 500, 24, 6, 40, 600, 12, 120, 600, 200, 120, 40, 60,
                                               200, 60 };
#define LOG_ONCE(kind, ...) do { if (g_logged[kind] < kLogLimit[kind]) { g_logged[kind]++; hf->log(self, __VA_ARGS__); } } while (0)

static uint32_t Get32(const uint8_t* at) { uint32_t v; memcpy(&v, at, 4); return v; }
static void Put32(uint8_t* at, uint32_t v) { memcpy(at, &v, 4); }
static uint64_t Get64(const uint8_t* at) { uint64_t v; memcpy(&v, at, 8); return v; }
static void Put64(uint8_t* at, uint64_t v) { memcpy(at, &v, 8); }

static uint64_t Vec2(float x, float y)
{
    uint32_t bx, by;
    memcpy(&bx, &x, 4);
    memcpy(&by, &y, 4);
    return (uint64_t)by << 32 | bx;
}

static uint8_t* Extra(const Panel* p, uint32_t k) { return p->widgets + (size_t)k * WIDGET_SIZE; }
static uint32_t PanelSlots(const Panel* p) { return GAME_SLOTS + p->extra; }
static uint8_t* GameSlot(uint8_t* panel, uint32_t i) { return panel + PANEL_SLOTS + (size_t)i * WIDGET_SIZE; }

/* ---- the extra widgets ------------------------------------------------------------------------------------------- */

static Panel* FindPanel(const uint8_t* panel)
{
    for (uint32_t i = 0; i < g_panel_count; i++)
        if (g_panels[i].panel == panel) return &g_panels[i];
    return NULL;
}

/* A table entry for the panel. When the table is full the oldest entry is reused; its widgets stay allocated (a panel
 * that still exists may point at them). Each entry has room for MAX_EXTRA widgets (about 75 KB), whatever the count:
 * a panel that comes back at the same address is built again in the same memory, with the count of that time. */
static Panel* AddPanel(uint8_t* panel)
{
    Panel* p = FindPanel(panel);
    if (p != NULL) return p;
    uint8_t* widgets = (uint8_t*)VirtualAlloc(NULL, (size_t)MAX_EXTRA * WIDGET_SIZE + STRIP_BYTES + CTL_BYTES,
                                              MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (widgets == NULL)
    {
        LOG_ONCE(LOG_BUILD, "could not allocate the extra slot widgets (error %lu)", GetLastError());
        return NULL;
    }
    if (g_panel_count < MAX_PANELS) p = &g_panels[g_panel_count++];
    else
    {
        p = &g_panels[g_evict_next];
        g_evict_next = (g_evict_next + 1) % MAX_PANELS;
        LOG_ONCE(LOG_BUILD, "panel table full: panel %p's entry goes to %p", (void*)p->panel, (void*)panel);
    }
    p->panel = panel;
    p->widgets = widgets;
    p->strip = widgets + (size_t)MAX_EXTRA * WIDGET_SIZE;
    p->ctl = p->strip + STRIP_BYTES;
    p->extra = p->rows = p->build_extra = 0;
    p->built = 0;
    p->failed = 0;
    p->focus = p->hover = p->pick_row = -1;
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->strip_pos = 0.0f;
    p->strip_tick = 0;
    p->ctl_ok = p->ctl_shown = p->synced = 0;
    p->ctl_hover = -1;
    p->strip_column = 0;
    p->strip_look = -1;
    p->fold_pos = 1.0f;
    p->fold_tick = 0;
    p->remote_seen = 0xFFFFFFFFu;
    return p;
}

/* ---- the fold strip ---------------------------------------------------------------------------------------------- */

/* A loadout of collapse_rows rows or more (2 by default: more than 8 slots) has a strip under its slots, unless
 * collapse is off. Folded, the card shows the game's four and the strip, with the number of slots it hides
 * ("SHOW [+12]"); a click on the strip, or the select button with the focus on it, shows the rows under the game's
 * four, above the strip ("HIDE [-12]"), and the same hides them again. So the card is only as tall as its rows while
 * the player wants to see them: the equipment row is anchored to the panel's top, and whatever another mod draws by
 * it goes up with every row (Dedicated Melee Slot's pick box left the screen with 16 slots and more).
 * The fold is one for every card, the other players' too (their strips show it and take no input), and every build of
 * the loadout screen starts folded: LoadoutCard_BuildPanel runs once for each card of each screen (two visits in one
 * session built the cards twice, at new addresses), and it is the only code that zeroes the panel's shown loadout.
 * A panel lays its slots out for the fold in the hooks that are given it (SyncFold), never from the table: an entry
 * outlives its panel.
 * The rows open and close over FOLD_SECONDS, unless collapse_animate is off: each panel has how far its rows are open
 * (fold_pos), and SyncFold moves it towards the fold by the time that has passed and lays the panel out for it, every
 * frame until it is there (the card's update calls the hover hook every frame). The game has tweens of its own for a
 * node's place, size and alpha, but a tween holds its node until it ends, and the extra slots are not the game's to
 * tear down.
 * Research: research/loadout-fold-findings.md. */
static void LabelText(uint8_t* node, const char* text);
static void SyncFold(Panel* p);
static int Locked(const uint8_t* widget);
static int LocalRecord(const uint8_t* loadout);
static uint8_t* g_commit_card; /* the local card to commit again at its next hover (see "the count's changes on the
                               * local card") */
static void UnfocusExtra(Panel* p);
static void CtlEditEnd(int keep);
static int GameFocused(void);
static void ToggleFold(Panel* p);

static int Folded(const Panel* p) { return p->strip_ok && p->folded; }

static float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/* How much of the rows under the game's four shows, 0 to 1: fold_pos eased at both ends (smoothstep, as the game
 * eases the card's own change of size). A panel without a strip in use shows them all. */
static float FoldOpen(const Panel* p)
{
    return p->strip_ok ? Smooth(p->fold_pos) : 1.0f;
}

/* How far the strip is in, 0 to 1, eased. */
static float StripIn(const Panel* p) { return p->strip_built ? Smooth(p->strip_pos) : 0.0f; }

/* The strip is in use with collapse_rows rows or more, and collapse on: on every card, each folding its own. */
static int StripWanted(const Panel* p) { return p->strip_built && g_fold_set && p->rows + 1 >= g_fold_rows; }

/* The control shows on the local player's card, outside the picker, and not while joined (the host's count is
 * everyone's: only the host or a player on their own changes it). */
static int CountHidden(void);       /* see "settings in force" */
static int CtlShown(const Panel* p)
{
    return p->ctl_ok && p->panel[PANEL_EXPANDED] && p->pick_row < 0 && !CountHidden();
}

/* The strip's text and colours. The frame's are a slot widget's own, plain, hovered and focused, and so is how thick
 * it is (SlotWidget_ApplyState, which lays the frame out again after it too); the text takes the same colours. */
static void StripDraw(Panel* p)
{
    if (!p->strip_ok) return;
    char text[24];
    wsprintfA(text, Folded(p) ? "SHOW [+%u]" : "HIDE [-%u]", p->extra);
    LabelText(p->strip + STRIP_TEXT, text);
    int look = p->strip_focus ? 2 : p->strip_hover ? 1 : 0;
    if (look == p->strip_look) return;
    p->strip_look = look;
    static const float kText[3][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    static const float kFill[3][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f } };
    static const float kFrame[3][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f } };
    node_set_color(p->strip + STRIP_TEXT, kText[look]);
    node_set_color(p->strip + STRIP_FILL, kFill[look]);
    if (g_frame_on)
    {
        uint8_t* frame = p->strip + STRIP_FRAME;
        float thick = look ? 3.0f : 2.0f;
        node_set_color(frame, kFrame[look]);
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        frame_layout(frame);
    }
}

/* Makes the strip and links it under the panel, after the extra widgets and on the same condition: its nodes must
 * have taken the UI context of the game's slots (the text's font comes from it). Without it the panel has no strip,
 * and shows every row. A panel gets one by the collapse settings at its build: collapse on, and collapse_rows rows or
 * more. */
static void BuildStrip(Panel* p, uint64_t want, const char* how)
{
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->strip_look = -1;
    if (!g_fold_on || !g_fold_set) return;
    uint8_t *box = p->strip, *fill = box + STRIP_FILL, *text = box + STRIP_TEXT, *frame = box + STRIP_FRAME;
    memset(box, 0, STRIP_BYTES);
    node_init(box, NODE_KIND_BOX);
    node_init(fill, NODE_KIND_FILL);
    Put32(fill + FILL_IMAGE, 0xFFFFFFFFu);
    text_init(text);
    if (g_frame_on) frame_init(frame, LAYER_CARD_FRAME);
    if (Get64(box + NODE_CONTEXT) != want || Get64(fill + NODE_CONTEXT) != want || Get64(text + NODE_CONTEXT) != want ||
        (g_frame_on && Get64(frame + NODE_CONTEXT) != want)) /* (the frame's images are made in the same call) */
    {
        LOG_ONCE(LOG_BUILD, "panel %p (%s): the fold strip got UI context %llx, the game's slots have %llx; no strip, "
                 "every row shows", (void*)p->panel, how, (unsigned long long)Get64(box + NODE_CONTEXT),
                 (unsigned long long)want);
        return;
    }
    node_set_size(box, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
    node_set_pivot(box, 0);
    node_set_anchor(box, 0);
    node_set_size(fill, Vec2(STRIP_FILL_WIDTH, STRIP_FILL_HEIGHT));
    node_set_position(fill, Vec2(SLOT_INSET, SLOT_INSET));
    node_set_alpha(fill, 1.0f);
    node_set_layer(fill, LAYER_CARD_FILL);
    node_add_child(box, fill, 0);
    if (g_frame_on)
    {
        /* its lines and its sides' gap before its size, then its layout, as SlotWidget_ApplyState does it */
        float thick = 2.0f, gap = STRIP_SIDE_GAP;
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        memcpy(frame + FRAME_SIDE_GAP, &gap, 4);
        node_set_size(frame, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
        node_set_alpha(frame, 1.0f);
        node_add_child(box, frame, 0);
        frame_layout(frame);
    }
    text_font(text, TEXT_STYLE_ROW, 1, 1, 1.0f, 0);
    node_set_pivot(text, Vec2(0.5f, 0.5f));
    node_set_anchor(text, Vec2(0.5f, 0.5f));
    node_set_alpha(text, 1.0f);
    node_set_layer(text, LAYER_CARD_TEXT);
    node_add_child(box, text, 0);
    node_add_child(p->panel, box, 0); /* placed by PlaceSlots */
    p->strip_built = 1;
    p->strip_ok = StripWanted(p);
    p->strip_pos = p->strip_ok ? 1.0f : 0.0f;
    p->strip_tick = 0;
    StripDraw(p);
    LOG_ONCE(LOG_FOLD, "panel %p (%s): fold strip linked, %s%s", (void*)p->panel, how,
             p->folded ? "folded" : "unfolded",
             p->strip_ok ? "" : " (not in use at this count)");
}

/* ---- the count control ------------------------------------------------------------------------------------------- */

/* A bar under the strip on the local player's card: "-", the count, "+". A click on - or +, the mouse wheel over the
 * bar, or a number typed after a click on the count changes the player's own slots, as the settings menu does (saved,
 * then in force), and every card follows at once (Recount). Off (grey) during a mission and at 4 or 20; not there
 * while joined. The mouse only (and the keyboard for typing). Made like the strip: boxes, filled rectangles, texts and
 * frames of the game's own, linked under the panel. */
static int CountLocked(void);       /* see "settings in force" */
static int SetCount(uint32_t slots);
static uint32_t OwnSlots(void);
static volatile LONG64 g_ctl_wheel_until; /* GetTickCount64: the mouse hook takes the wheel for the bar until then */
static volatile LONG g_ctl_wheel_steps;   /* + up, - down */
static volatile LONG g_ctl_editing; /* the count is being typed (the local card's): the keyboard hook takes every key */
static volatile LONG64 g_ctl_edit_seen; /* GetTickCount64 of the last update that saw it (the hook lets go 250 ms on) */
static char g_ctl_typed[4];         /* ... what was typed so far */
static volatile LONG g_ctl_clicked;  /* the mouse hook saw a left click (a click elsewhere ends the typing) */
static int g_keyboard_ok;            /* the keyboard hook is in (typing needs it) */
/* Keys the keyboard hook took while typing, for the game thread (a ring of 16, the hook's thread writes) */
static SRWLOCK g_typed_lock = SRWLOCK_INIT;
static uint32_t g_typed_keys[16], g_typed_head, g_typed_tail;

/* Each part's look: 0 plain, 1 hovered, 2 being typed into (yellow), 3 off (grey). As the strip's: the frame thicker
 * and white or yellow when hovered or typed into. */
static void CtlPartDraw(Panel* p, int part, int look)
{
    if (look == p->ctl_looks[part]) return;
    p->ctl_looks[part] = look;
    static const float kText[4][3] = { { 0.694f, 0.694f, 0.694f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                       { 0.35f, 0.35f, 0.35f } };
    static const float kFill[4][3] = { { 0.141f, 0.141f, 0.141f }, { 0.2f, 0.2f, 0.2f }, { 0.2f, 0.2f, 0.2f },
                                       { 0.141f, 0.141f, 0.141f } };
    static const float kFrame[4][3] = { { 0.4f, 0.4f, 0.4f }, { 1.0f, 1.0f, 1.0f }, { 1.0f, 0.914f, 0.0f },
                                        { 0.25f, 0.25f, 0.25f } };
    uint8_t* base = p->ctl + CTL_PART(part);
    node_set_color(base + CTL_PART_TEXT, kText[look]);
    node_set_color(base + CTL_PART_FILL, kFill[look]);
    if (g_frame_on)
    {
        uint8_t* frame = base + CTL_PART_FRAME;
        float thick = look == 1 || look == 2 ? 3.0f : 2.0f;
        node_set_color(frame, kFrame[look]);
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        frame_layout(frame);
    }
}

static void CtlDraw(Panel* p)
{
    if (!p->ctl_ok) return;
    char text[8];
    if (g_ctl_editing) wsprintfA(text, "%s_", g_ctl_typed);
    else wsprintfA(text, "%u", g_slots);
    LabelText(p->ctl + CTL_PART(CTL_COUNT_PART) + CTL_PART_TEXT, text); /* (only when it changed) */
    int locked = CountLocked();
    int minus_on = !locked && g_slots > GAME_SLOTS, plus_on = !locked && g_slots < MAX_SLOTS;
    CtlPartDraw(p, CTL_MINUS_PART, !minus_on ? 3 : p->ctl_hover == CTL_MINUS_PART ? 1 : 0);
    CtlPartDraw(p, CTL_PLUS_PART, !plus_on ? 3 : p->ctl_hover == CTL_PLUS_PART ? 1 : 0);
    CtlPartDraw(p, CTL_COUNT_PART, locked ? 3 : g_ctl_editing ? 2 : p->ctl_hover == CTL_COUNT_PART ? 1 : 0);
}

/* One part: a box at x in the bar, a filled rectangle 5 inside it, a text in its middle and a frame round it. */
static int CtlPart(uint8_t* bar, int part, float x, float width, uint64_t want)
{
    uint8_t *box = bar + CTL_PART(part), *fill = box + CTL_PART_FILL, *text = box + CTL_PART_TEXT,
            *frame = box + CTL_PART_FRAME;
    node_init(box, NODE_KIND_BOX);
    node_init(fill, NODE_KIND_FILL);
    Put32(fill + FILL_IMAGE, 0xFFFFFFFFu);
    text_init(text);
    if (g_frame_on) frame_init(frame, LAYER_CARD_FRAME);
    if (Get64(box + NODE_CONTEXT) != want || Get64(fill + NODE_CONTEXT) != want || Get64(text + NODE_CONTEXT) != want ||
        (g_frame_on && Get64(frame + NODE_CONTEXT) != want))
        return 0;
    node_set_size(box, Vec2(width, STRIP_HEIGHT));
    node_set_pivot(box, 0);
    node_set_anchor(box, 0);
    node_set_position(box, Vec2(x, 0.0f));
    node_set_size(fill, Vec2(width - 2.0f * SLOT_INSET, STRIP_FILL_HEIGHT));
    node_set_position(fill, Vec2(SLOT_INSET, SLOT_INSET));
    node_set_alpha(fill, 1.0f);
    node_set_layer(fill, LAYER_CARD_FILL);
    node_add_child(box, fill, 0);
    if (g_frame_on)
    {
        float thick = 2.0f, gap = STRIP_SIDE_GAP;
        memcpy(frame + FRAME_THICKNESS, &thick, 4);
        memcpy(frame + FRAME_SIDE_GAP, &gap, 4);
        node_set_size(frame, Vec2(width, STRIP_HEIGHT));
        node_set_alpha(frame, 1.0f);
        node_add_child(box, frame, 0);
        frame_layout(frame);
    }
    text_font(text, TEXT_STYLE_ROW, 1, 1, 1.0f, 0);
    node_set_pivot(text, Vec2(0.5f, 0.5f));
    node_set_anchor(text, Vec2(0.5f, 0.5f));
    node_set_alpha(text, 1.0f);
    node_set_layer(text, LAYER_CARD_TEXT);
    node_add_child(box, text, 0);
    node_add_child(bar, box, 0);
    return 1;
}

static void BuildCtl(Panel* p, uint64_t want, const char* how)
{
    p->ctl_ok = p->ctl_shown = 0;
    p->ctl_hover = -1;
    p->ctl_looks[0] = p->ctl_looks[1] = p->ctl_looks[2] = -1;
    if (!g_fold_on) return; /* (the strip's code: boxes, rectangles and text) */
    uint8_t* bar = p->ctl;
    memset(bar, 0, CTL_BYTES);
    node_init(bar, NODE_KIND_BOX);
    const float gap = SLOT_PITCH - 80.0f; /* 5, as between two slots */
    if (Get64(bar + NODE_CONTEXT) != want || !CtlPart(bar, CTL_MINUS_PART, 0.0f, CTL_BTN, want) ||
        !CtlPart(bar, CTL_COUNT_PART, CTL_BTN + gap, STRIP_WIDTH - 2.0f * (CTL_BTN + gap), want) ||
        !CtlPart(bar, CTL_PLUS_PART, STRIP_WIDTH - CTL_BTN, CTL_BTN, want))
    {
        LOG_ONCE(LOG_BUILD, "panel %p (%s): the count control got another UI context; none", (void*)p->panel, how);
        return;
    }
    node_set_size(bar, Vec2(STRIP_WIDTH, STRIP_HEIGHT));
    node_set_pivot(bar, 0);
    node_set_anchor(bar, 0);
    node_add_child(p->panel, bar, 0); /* placed by PlaceSlots */
    LabelText(bar + CTL_PART(CTL_MINUS_PART) + CTL_PART_TEXT, "-"); /* (texts once linked, as the strip's) */
    LabelText(bar + CTL_PART(CTL_PLUS_PART) + CTL_PART_TEXT, "+");
    p->ctl_ok = 1;
    CtlDraw(p);
}

/* Typing the count: a click on it, then digits (top row or numpad) and Backspace; Enter or a click elsewhere puts the
 * number in, Esc drops it. While typing, the keyboard hook (on the wheel's thread) takes every key before the game sees
 * it (Windows keys and Alt+Tab aside), so nothing else of the game's reacts; it lets go by itself if the card stops
 * updating. */
static void CtlEditEnd(int keep)
{
    if (!g_ctl_editing) return;
    InterlockedExchange(&g_ctl_editing, 0);
    if (keep && g_ctl_typed[0] != 0)
    {
        uint32_t n = 0;
        for (const char* d = g_ctl_typed; *d; d++) n = n * 10 + (uint32_t)(*d - '0');
        n = n < GAME_SLOTS ? GAME_SLOTS : n > MAX_SLOTS ? MAX_SLOTS : n;
        SetCount(n);
        play_sound(0, SOUND_PICKED); /* a number put in: the stratagem picker's sound for a pick */
    }
    g_ctl_typed[0] = 0;
}

static void CtlEditKeys(void)
{
    for (;;)
    {
        uint32_t key = 0;
        AcquireSRWLockExclusive(&g_typed_lock);
        int any = g_typed_tail != g_typed_head;
        if (any) key = g_typed_keys[g_typed_tail++ % 16];
        ReleaseSRWLockExclusive(&g_typed_lock);
        if (!any) break;
        if (!g_ctl_editing) continue;
        int digit = key >= '0' && key <= '9' ? (int)(key - '0') : key >= VK_NUMPAD0 && key <= VK_NUMPAD9 ?
                    (int)(key - VK_NUMPAD0) : -1;
        size_t len = strlen(g_ctl_typed);
        if (digit >= 0 && len < 2)
        {
            g_ctl_typed[len] = (char)('0' + digit);
            g_ctl_typed[len + 1] = 0;
        }
        else if (key == VK_BACK && len > 0) g_ctl_typed[len - 1] = 0;
        else if (key == VK_RETURN) CtlEditEnd(1);
        else if (key == VK_ESCAPE) CtlEditEnd(0);
    }
}

/* Every frame, from the local card's hover: what the cursor is over, the wheel, the typing. */
static void CtlUpdate(Panel* p, uint8_t* cursor, uint8_t cursor_off)
{
    /* While a part waits for its layout (a frame drawn thicker or thinner makes its box wait a frame), the hover stays
     * as it was, as the strip's does: tested then, it would drop, draw the frame back, and flicker. */
    int waiting = (Get32(p->ctl + NODE_FLAGS) & NODE_UNPLACED) != 0;
    for (int part = 0; part < 3 && !waiting; part++)
        waiting = (Get32(p->ctl + CTL_PART(part) + NODE_FLAGS) & NODE_UNPLACED) != 0 ||
                  (g_frame_on && (Get32(p->ctl + CTL_PART(part) + CTL_PART_FRAME + NODE_FLAGS) & NODE_UNPLACED) != 0);
    int over = waiting ? p->ctl_hover : -1;
    if (!waiting && !cursor_off)
        for (int part = 0; part < 3 && over < 0; part++)
            if (cursor_over(cursor, p->ctl + CTL_PART(part), 0)) over = part;
    if (cursor_off) over = -1;
    if (over >= 0 && over != p->ctl_hover) play_sound(0, SOUND_MOVE); /* onto a part: a slot's hover sound */
    p->ctl_hover = over;
    int locked = CountLocked();
    if (locked) CtlEditEnd(0);
    ULONGLONG ms = GetTickCount64();
    InterlockedExchange64(&g_ctl_wheel_until, over >= 0 && !locked ? (LONG64)(ms + 250u) : 0);
    LONG steps = InterlockedExchange(&g_ctl_wheel_steps, 0);
    if (steps != 0 && !locked)
    {
        CtlEditEnd(0);
        int want = (int)OwnSlots() + steps;
        want = want < (int)GAME_SLOTS ? (int)GAME_SLOTS : want > (int)MAX_SLOTS ? (int)MAX_SLOTS : want;
        if (SetCount((uint32_t)want)) play_sound(0, SOUND_MOVE);
    }
    InterlockedExchange64(&g_ctl_edit_seen, (LONG64)ms);
    CtlEditKeys();
    /* a click anywhere but on the count puts the number in (one on the count is CtlClick's) */
    if (InterlockedExchange(&g_ctl_clicked, 0) && g_ctl_editing && over != CTL_COUNT_PART) CtlEditEnd(1);
    CtlDraw(p);
}

/* A click on the local card (Nav): on -, + or the count. 1 if the bar took it. Any click ends typing. */
static int CtlClick(Panel* p)
{
    int part = CtlShown(p) ? p->ctl_hover : -1;
    if (part != CTL_COUNT_PART) CtlEditEnd(1);
    if (part < 0 || CountLocked()) return part >= 0;
    if (part == CTL_COUNT_PART)
    {
        if (g_ctl_editing) CtlEditEnd(1);
        else if (g_keyboard_ok)
        {
            g_ctl_typed[0] = 0;
            AcquireSRWLockExclusive(&g_typed_lock);
            g_typed_tail = g_typed_head; /* nothing from before */
            ReleaseSRWLockExclusive(&g_typed_lock);
            InterlockedExchange64(&g_ctl_edit_seen, (LONG64)GetTickCount64());
            InterlockedExchange(&g_ctl_clicked, 0);
            InterlockedExchange(&g_ctl_editing, 1);
            play_sound(0, SOUND_SELECT);
        }
    }
    else if (SetCount(OwnSlots() + (part == CTL_PLUS_PART ? 1u : (uint32_t)-1)))
        play_sound(0, SOUND_PICKED); /* as a typed number put in */
    CtlDraw(p);
    return 1;
}

/* ---- the extra widgets (continued) ------------------------------------------------------------------------------- */

/* Builds the extra widgets the way LoadoutCard_BuildPanel builds the game's four, and links them under the panel. A
 * node takes a UI context when it is initialised (node + 248); if the extras did not get the game's four's, they are
 * not linked (built lazily, at another time than the screen's build, they might not). */
static void BuildExtras(Panel* p, const char* how)
{
    p->strip_built = p->strip_ok = p->strip_focus = p->strip_hover = 0;
    p->extra = g_extra; /* the count now; Recount follows it while the card is up */
    p->rows = (PanelSlots(p) - 1) / PER_ROW;
    uint64_t want = Get64(p->panel + PANEL_SLOTS + NODE_CONTEXT);
    for (uint32_t k = 0; k < MAX_EXTRA; k++)
    {
        uint8_t* w = Extra(p, k);
        widget_init(w, 0, 0);
        uint64_t got = Get64(w + NODE_CONTEXT);
        if (got != want)
        {
            LOG_ONCE(LOG_BUILD, "panel %p (%s): the extra slots got UI context %llx, the game's slots have %llx; not shown",
                     (void*)p->panel, how, (unsigned long long)got, (unsigned long long)want);
            p->failed = 1;
            return;
        }
    }
    for (uint32_t k = 0; k < MAX_EXTRA; k++)
    {
        uint8_t* w = Extra(p, k); /* placed by PlaceSlots */
        node_set_pivot(w, 0);
        node_set_anchor(w, 0);
        node_add_child(p->panel, w, 0);
    }
    p->built = 1;
    p->failed = 0;
    p->focus = p->hover = p->pick_row = -1;
    LOG_ONCE(LOG_BUILD, "panel %p (%s): %u extra slots linked, UI context %llx", (void*)p->panel, how, p->extra,
             (unsigned long long)want);
    p->folded = 1; /* a new loadout screen's cards start folded */
    p->click_was = 0;
    BuildStrip(p, want, how);
    BuildCtl(p, want, how);
    p->fold_pos = Folded(p) ? 0.0f : 1.0f; /* a new panel starts at its fold, without moving there */
    p->fold_tick = 0;
}

/* The panel taller by the rows it shows under the game's four, and by the strip (the card's frame follows the panel's
 * height when the card updates; the equipment row is anchored to the panel's top, so it moves up with it). The game
 * sets the height in BuildPanel and in every refresh that runs, so this follows both. */
static void FitPanel(Panel* p)
{
    uint8_t* panel = p->panel;
    float want = PANEL_HEIGHT + (panel[PANEL_EXPANDED] ? PANEL_HEIGHT_EXPANDED : 0.0f) +
                 FoldOpen(p) * (float)p->rows * SLOT_PITCH + StripIn(p) * STRIP_STEP + (p->ctl_shown ? CTL_STEP : 0.0f);
    float width, height;
    memcpy(&width, panel + NODE_SIZE_X, 4);
    memcpy(&height, panel + NODE_SIZE_Y, 4);
    if (height != want) node_set_size(panel, Vec2(width, want));
}

/* Where the slots go: the game's four (and the booster box) move up by the rows shown under them, and those rows take
 * their place and below; the UI's y grows upwards, from the panel's bottom. With a strip, it has the place at the
 * bottom and every row is STRIP_STEP higher; folded, the rows under the game's four go far to the right, out of sight.
 * On the way between the two (FoldOpen) the game's four are a part of the way up, and a row under them is at its
 * place once they have passed half of it, fading in until they have passed all of it: nothing cuts a row off, so it
 * cannot slide out from behind the strip. The fade is the alpha of the widget's box, which SlotWidget_ApplyState
 * sets too (1.0, or 0.5 for a locked slot) at each change of the slot's state; it is set here again at each step.
 * pick_row >= 0: the stratagem picker is open on a slot of that row. The card then shows one row, at the game's row's
 * usual place (the rest of the panel is behind the card's header): that row goes there, the others and the strip past
 * the card's right edge. */
#define HIDE_X 4000.0f
static void PlaceSlots(Panel* p, int pick_row)
{
    p->pick_row = pick_row;
    float open = FoldOpen(p) * (float)p->rows; /* rows under the game's four that have room, and a part of one */
    p->ctl_shown = CtlShown(p);
    float ctl = p->ctl_shown ? CTL_STEP : 0.0f, strip = StripIn(p);
    float base = SLOT_ORIGIN + ctl + strip * STRIP_STEP;
    for (uint32_t slot = 0; slot < PanelSlots(p); slot++)
    {
        int row = (int)(slot / PER_ROW);
        uint8_t* w = slot < GAME_SLOTS ? GameSlot(p->panel, slot) : Extra(p, slot - GAME_SLOTS);
        float x = SLOT_ORIGIN + (float)(slot % PER_ROW) * SLOT_PITCH;
        float y = base + (row == 0 ? open : (float)((int)p->rows - row)) * SLOT_PITCH;
        float fade = 1.0f;
        if (pick_row >= 0)
        {
            if (row == pick_row) y = SLOT_ORIGIN;
            else x += HIDE_X;
        }
        else if (row > 0)
        {
            fade = (open - (float)((int)p->rows - row)) * 2.0f - 1.0f;
            fade = fade < 0.0f ? 0.0f : fade > 1.0f ? 1.0f : fade;
            if (fade == 0.0f) x += HIDE_X;
        }
        node_set_position(w, Vec2(x, y));
        if (row > 0 && p->strip_built) node_set_alpha(w, fade * (Locked(w) ? 0.5f : 1.0f));
    }
    for (uint32_t k = p->extra; k < MAX_EXTRA; k++) /* past the count: out of sight */
        node_set_position(Extra(p, k), Vec2(SLOT_ORIGIN + HIDE_X, SLOT_ORIGIN));
    float booster_x = BOOSTER_X, booster_y = base + open * SLOT_PITCH;
    if (pick_row >= 0)
    {
        if (pick_row == 0) booster_y = SLOT_ORIGIN;
        else booster_x += HIDE_X;
    }
    node_set_position(p->panel + PANEL_BOOSTER, Vec2(booster_x, booster_y));
    if (p->strip_built) /* sliding down and fading as it goes out of use, the other way as it comes in */
    {
        int gone = pick_row >= 0 || strip == 0.0f;
        node_set_position(p->strip, Vec2(SLOT_ORIGIN + (gone ? HIDE_X : 0.0f),
                                         SLOT_ORIGIN + ctl - (1.0f - strip) * STRIP_DROP));
        node_set_alpha(p->strip, strip);
    }
    if (p->ctl_ok) node_set_position(p->ctl, Vec2(SLOT_ORIGIN + (p->ctl_shown ? 0.0f : HIDE_X), SLOT_ORIGIN));
    FitPanel(p);
    StripDraw(p); /* its text says which way the fold goes */
    CtlDraw(p);
}

/* The screen's local card. Its place is read from the game's code at each use: a mod that makes room for more cards
 * moves them and rewrites the code that addresses them, after this mod has started (Complex Operations' build for
 * eight players puts them at screen + 0x2789A8). */
static uint8_t* LocalCard(uint8_t* screen)
{
    int32_t offset;
    memcpy(&offset, (const void*)(game + RVA_SCREEN_CARDS + LEA_DISPLACEMENT), 4);
    return screen + offset;
}

/* The layout for the loadout screen's picker state: one row while it picks a stratagem (the target's) or a booster (the
 * game's four, with the booster box), all of them otherwise. */
static void SyncPickLayout(uint8_t* screen)
{
    uint8_t* card = LocalCard(screen);
    Panel* p = FindPanel(card + CARD_PANEL);
    if (p == NULL || !p->built) return;
    int want = -1;
    uint32_t mode = Get32(screen + SCREEN_PICKER_MODE);
    if (mode == PICKER_STRATAGEMS && Get32(card + CARD_MODE) == 0)
    {
        uint32_t target = Get32(screen + SCREEN_PICKER_SLOT);
        if (target < PanelSlots(p)) want = (int)(target / PER_ROW);
    }
    else if (mode == PICKER_BOOSTERS && Get32(card + CARD_MODE) == 0) want = 0;
    if (want != p->pick_row) PlaceSlots(p, want);
    SyncFold(p); /* the picker's move on to an extra slot unfolds (ClosePicker) */
}

/* A panel's extra slots, built at its first sight since its build, with the count it had then (build_extra, which
 * BuildPanel sets). None for a card built at 4: it stays the game's until its next build, whatever the count does in
 * between. A panel with no entry was built before the hooks: with the rest of the hooks, the count now (the first
 * screen comes after them anyway); after late hooks none, as its screen may be up already. */
static Panel* ReadyPanel(uint8_t* panel, const char* how)
{
    Panel* p = FindPanel(panel);
    if (p == NULL)
    {
        if (g_late_hooks)
        {
            if (g_late_hooks)
                LOG_ONCE(LOG_BUILD, "panel %p (%s): built before the loadout hooks went in; its extra slots come at its "
                         "next build", (void*)panel, how);
            return NULL;
        }
        p = AddPanel(panel);
        if (p != NULL) p->build_extra = g_extra;
    }
    if (p == NULL) return NULL;
    if (!p->built && !p->failed)
    {
        BuildExtras(p, how);
        if (p->built) PlaceSlots(p, -1);
    }
    return p->built ? p : NULL;
}

/* A type's info row from the table the game uses, or NULL. The lea names the table: the game's own, of INFO_VANILLA
 * types, unless a mod adds stratagems. Then HellForge has moved it (and patched the lea) to one with room for
 * INFO_MOVED types (0.4) or more (0.5: 1,024 more than the game's), and RVA_G_STRATAGEM_ROWS holds how many it has.
 * 0.5 keeps that number there; on 0.4 the game sets it back to 149 when it loads its stratagem settings again. */
static const uint8_t* Info(uint32_t type)
{
    const uint8_t* lea = (const uint8_t*)(game + RVA_COOLDOWN_TABLE);
    int32_t disp;
    memcpy(&disp, lea + 3, 4);
    const uint8_t* const* table = (const uint8_t* const*)(lea + 7 + disp);
    uint32_t types = INFO_VANILLA;
    if ((uintptr_t)table != game + RVA_STRATAGEM_INFO)
    {
        types = Get32((const uint8_t*)(game + RVA_G_STRATAGEM_ROWS));
        if (types < INFO_MOVED) types = INFO_MOVED;
    }
    return type != 0 && type < types ? table[type] : NULL;
}

/* Would the refresh show this type? (its own filter: a known type with the flag, not 77 or 90 in the special mode) */
static int Shown(uint32_t type)
{
    const uint8_t* info = Info(type);
    if (info == NULL || (info[INFO_FLAGS] & 2) == 0) return 0;
    if ((type == 77 || type == 90) && special_mode()) return 0;
    return 1;
}

/* The record's shown entries after the first four, the way the refresh counts them: each one's index into the record,
 * at most `limit`. */
static uint32_t ExtraEntries(const uint8_t* loadout, uint32_t* index, uint32_t* count_out, uint32_t limit)
{
    uint32_t count = Get32(loadout + LOADOUT_COUNT), shown = 0, found = 0;
    if (count > LOADOUT_MAX) count = LOADOUT_MAX;
    for (uint32_t j = 0; j < count && found < limit; j++)
    {
        if (!Shown(Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT))) continue;
        if (shown++ < GAME_SLOTS) continue; /* one of the game's four */
        index[found++] = j;
    }
    if (count_out != NULL) *count_out = count;
    return found;
}

/* ---- other players' cards ---------------------------------------------------------------------------------------- */

/* The game sends a player's loadout to the others with its first 4 stratagems only, so another player's card would
 * show its extra slots empty. Each machine sends its own picks 5 and up to the others through HellForge's mod channel
 * (SDK 16: send, HF_ON_MESSAGE), when they change and every REMOTE_RESEND_MS while another player's card is shown (a
 * late joiner gets them too); a card whose record holds no extra entries shows the ones its player sent. Display only:
 * the records stay as the game wrote them. */
#define RECORD_PEER 0x9E8u           /* u64: the player a loadout screen record is (screen + slot * 0x9F0 + 0x10) */
#define REMOTE_MAGIC 0x3153534Du     /* "MSS1": a message of picks 5 and up */
#define REMOTE_MAX 8u                /* players remembered */
#define REMOTE_RESEND_MS 2000u
#define REMOTE_SEEN_MS 3000u         /* another player's card was shown this recently: keep sending */
typedef struct { uint32_t magic, count, types[MAX_EXTRA]; } RemoteMessage;
typedef struct { uint64_t peer; uint32_t count, types[MAX_EXTRA]; } Remote;
static Remote g_remote[REMOTE_MAX];
static uint32_t g_remote_count, g_remote_next;
static uint32_t g_remote_serial; /* counts the messages taken in: a card refills when it has not seen the latest */
static int g_can_send;           /* this HellForge has the mod channel */

static uint64_t RecordPeer(const uint8_t* loadout) { return loadout != NULL ? Get64(loadout + RECORD_PEER) : 0; }

static const Remote* FindRemote(uint64_t peer)
{
    if (peer == 0) return NULL;
    for (uint32_t i = 0; i < g_remote_count; i++)
        if (g_remote[i].peer == peer) return &g_remote[i];
    return NULL;
}

static void OnMessage(HfMod* mod, const HfEventInfo* event, void* user)
{
    (void)mod; (void)user;
    if (event->kind != HF_ON_MESSAGE || event->size < sizeof(HfMessageEvent)) return;
    const HfMessageEvent* m = (const HfMessageEvent*)event;
    RemoteMessage in;
    if (m->bytes < 8 || m->bytes > sizeof in) return;
    memset(&in, 0, sizeof in);
    memcpy(&in, m->data, m->bytes);
    if (in.magic != REMOTE_MAGIC || in.count > MAX_EXTRA || m->bytes != 8 + in.count * 4)
    {
        LOG_ONCE(LOG_REMOTE, "a message from player %llx that is not this mod's picks (%u bytes): left out",
                 (unsigned long long)m->from, m->bytes);
        return;
    }
    Remote* r = (Remote*)FindRemote(m->from);
    if (r == NULL)
    {
        if (g_remote_count < REMOTE_MAX) r = &g_remote[g_remote_count++];
        else r = &g_remote[g_remote_next], g_remote_next = (g_remote_next + 1) % REMOTE_MAX;
        r->peer = m->from;
        r->count = 0xFFFFFFFFu;
    }
    if (r->count == in.count && memcmp(r->types, in.types, in.count * 4) == 0) return; /* a resend */
    char list[MAX_EXTRA * 12] = "";
    for (uint32_t k = 0; k < in.count; k++)
    {
        char one[12];
        wsprintfA(one, " %u", in.types[k]);
        lstrcatA(list, one);
    }
    LOG_ONCE(LOG_REMOTE, "player %llx sent picks 5 and up: %u of them,%s", (unsigned long long)m->from, in.count,
             in.count ? list : " none");
    r->count = in.count;
    memset(r->types, 0, sizeof r->types);
    memcpy(r->types, in.types, in.count * 4);
    g_remote_serial++;
}

static void FillExtras(Panel* p, const uint8_t* loadout)
{
    uint32_t index[MAX_EXTRA], count = 0, found = 0;
    if (loadout != NULL) found = ExtraEntries(loadout, index, &count, p->extra);
    /* Another player's card: what that player sent, whatever the record holds. The game syncs their record with their
     * first 4 only, or, to a player who joins later, with the first 16 (so 12 extra: the rest would stay empty). */
    const Remote* r = FindRemote(RecordPeer(loadout));
    if (r != NULL) found = 0;
    for (uint32_t k = 0; k < MAX_EXTRA; k++) /* (past the count: empty) */
    {
        uint32_t type = k >= p->extra ? 0 : k < found ? Get32(loadout + LOADOUT_SLOTS + index[k] * LOADOUT_SLOT) :
                        r != NULL && k < r->count ? r->types[k] : 0;
        if (Get32(Extra(p, k) + WIDGET_TYPE) != type) widget_set_type(Extra(p, k), type);
    }
    p->remote_seen = g_remote_serial;
    if (found != 0) LOG_ONCE(LOG_REFRESH, "refresh panel %p: record %p holds %u, %u in the extra slots", (void*)p->panel,
             (const void*)loadout, count, found);
    else if (r != NULL)
        LOG_ONCE(LOG_REMOTE, "panel %p shows player %llx: the record holds %u, the extra slots take the %u that player sent",
                 (void*)p->panel, (unsigned long long)r->peer, count, r->count < p->extra ? r->count : p->extra);
}

static uint64_t LocalPeer(void);

/* Every frame, from each card's hover test (the cards exist then): sends the local card's picks 5 and up when they
 * changed or are due again, and refills another player's card when a message came in since it last filled. */
static void RemoteCards(Panel* p)
{
    const uint8_t* loadout = (const uint8_t*)(uintptr_t)Get64(p->panel + PANEL_SHOWN);
    uint64_t peer = RecordPeer(loadout), local = LocalPeer();
    if (peer == 0 || local == 0) return;
    ULONGLONG ms = GetTickCount64();
    static ULONGLONG others_seen, last_sent;
    static RemoteMessage sent = {0, 0xFFFFFFFFu, {0}};
    if (peer != local)
    {
        others_seen = ms;
        static uint64_t logged[REMOTE_MAX];
        int known = 0;
        for (uint32_t i = 0; i < REMOTE_MAX && !known; i++) known = logged[i] == peer;
        for (uint32_t i = 0; i < REMOTE_MAX && !known; i++)
            if (logged[i] == 0)
            {
                logged[i] = peer, known = 1;
                LOG_ONCE(LOG_REMOTE, "panel %p is player %llx's card: its record %p holds %u", (void*)p->panel,
                         (unsigned long long)peer, (const void*)loadout, Get32(loadout + LOADOUT_COUNT));
            }
        if (p->remote_seen != g_remote_serial) FillExtras(p, loadout);
        return;
    }
    if (!g_can_send || ms - others_seen > REMOTE_SEEN_MS) return;
    RemoteMessage out = {REMOTE_MAGIC, 0, {0}};
    for (uint32_t k = 0; k < p->extra; k++)
    {
        const uint8_t* w = Extra(p, k);
        out.types[k] = Locked(w) ? 0 : Get32(w + WIDGET_TYPE);
        if (out.types[k] != 0) out.count = k + 1;
    }
    int changed = out.count != sent.count || memcmp(out.types, sent.types, out.count * 4) != 0;
    if (!changed && ms - last_sent < REMOTE_RESEND_MS) return;
    last_sent = ms;
    if (hf->send(self, HF_TO_ALL, &out, 8 + out.count * 4) != 0) return; /* refused: the log says why; tried again */
    if (changed) LOG_ONCE(LOG_REMOTE, "sent this card's picks 5 and up to the other players: %u of them", out.count);
    sent = out;
}

/* ---- focus ------------------------------------------------------------------------------------------------------- */


static void SetState(uint8_t* widget, uint16_t bit, int on)
{
    uint16_t state, now;
    memcpy(&state, widget + WIDGET_STATE, 2);
    now = on ? (uint16_t)(state | bit) : (uint16_t)(state & ~bit);
    if (now == state) return;
    memcpy(widget + WIDGET_STATE, &now, 2);
    apply_state(widget);
}

static int Locked(const uint8_t* widget)
{
    uint16_t state;
    memcpy(&state, widget + WIDGET_STATE, 2);
    return (state & STATE_LOCKED) != 0;
}

/* Focus on extra slot k: the game's focus on its slot 4 (index 3, through the original setter), drawn unfocused, and
 * the extra slot drawn focused. */
static void FocusExtra(Panel* p, int k)
{
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    g_set_focus(p->panel, GAME_SLOTS - 1);
    SetState(GameSlot(p->panel, GAME_SLOTS - 1), STATE_FOCUS, 0);
    p->focus = k;
    SetState(Extra(p, (uint32_t)k), STATE_FOCUS, 1);
    if (p->strip_focus)
    {
        p->strip_focus = 0;
        StripDraw(p);
    }
}

/* Focus on the fold strip, the same way: the game's focus on its slot 4, drawn unfocused, and the strip drawn
 * focused. The select button is then the strip's (Nav), not the game's slot 4's. */
static void FocusStrip(Panel* p)
{
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    p->focus = -1;
    g_set_focus(p->panel, GAME_SLOTS - 1);
    SetState(GameSlot(p->panel, GAME_SLOTS - 1), STATE_FOCUS, 0);
    p->strip_focus = 1;
    StripDraw(p);
}

/* Off the extra slot or the strip; the game's next SetFocus then starts from no focus (its slot 4 is already drawn
 * unfocused). */
static void UnfocusExtra(Panel* p)
{
    if (p->focus < 0 && !p->strip_focus) return;
    if (p->focus >= 0) SetState(Extra(p, (uint32_t)p->focus), STATE_FOCUS, 0);
    p->focus = -1;
    if (p->strip_focus)
    {
        p->strip_focus = 0;
        StripDraw(p);
    }
    Put32(p->panel + PANEL_FOCUS, 0xFFFFFFFFu);
    Put32(p->panel + PANEL_PREV_FOCUS, 0xFFFFFFFFu);
}

/* The panel's rows a step further towards the fold as it is now, and its layout for that (see "the fold strip"): by
 * the time since the last step, so the whole way takes FOLD_SECONDS at any frame rate. The first call after the fold
 * changed only starts the clock (and the strip's text changes). While the picker has the card, the rows are not in
 * their places anyway: there they are at the fold at once, as they always are with collapse_animate off. A slot that
 * goes out of sight loses the focus. */
/* One position a step towards `to`, by the time since its last step (the first call only starts the clock). */
static void StepTo(float* pos, LONGLONG* tick, float to, int at_once, LONGLONG now)
{
    static LONGLONG per_second;
    if (per_second == 0)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        per_second = frequency.QuadPart;
    }
    if (*pos == to) { *tick = 0; return; }
    if (at_once) *pos = to;
    else if (*tick != 0)
    {
        float step = (float)((double)(now - *tick) / (double)per_second) / FOLD_SECONDS;
        if (to > *pos) *pos = *pos + step < to ? *pos + step : to;
        else *pos = *pos - step > to ? *pos - step : to;
    }
    *tick = *pos == to ? 0 : now;
}

static void SyncFold(Panel* p)
{
    if (!p->built) return;
    float fold_to = Folded(p) ? 0.0f : 1.0f, strip_to = p->strip_ok ? 1.0f : 0.0f;
    if (p->fold_pos == fold_to && p->strip_pos == strip_to)
    {
        p->fold_tick = p->strip_tick = 0;
        return;
    }
    if (fold_to == 0.0f && p->focus >= 0) UnfocusExtra(p);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    int at_once = p->pick_row >= 0 || !g_fold_animate;
    StepTo(&p->fold_pos, &p->fold_tick, fold_to, at_once, now.QuadPart);
    StepTo(&p->strip_pos, &p->strip_tick, strip_to, at_once, now.QuadPart);
    PlaceSlots(p, p->pick_row);
}

/* The strip and the control as the card is now: the strip in use or not (it comes into use folded), the control shown
 * or not (the card's local flag comes with its refresh, after its build, and a host's arrival hides it). The first
 * time after a build, the strip is in place at once; after that it slides. */
static void SyncState(Panel* p)
{
    int strip = StripWanted(p), ctl = CtlShown(p);
    if (strip != p->strip_ok || ctl != p->ctl_shown || !p->synced)
    {
        if (strip && !p->strip_ok)
        {
            p->folded = 1; /* back in use: folded, whatever the fold was before */
            p->fold_pos = 0.0f;
        }
        if (!strip && p->strip_focus) UnfocusExtra(p);
        p->strip_ok = strip;
        if (!p->synced) p->strip_pos = strip ? 1.0f : 0.0f;
        if (!ctl && g_ctl_editing && p->panel[PANEL_EXPANDED]) CtlEditEnd(0);
        PlaceSlots(p, p->pick_row);
    }
    p->synced = 1;
}

/* The count in force changed while the card is up: it shows that many extra slots from now on. Slots taken away are
 * emptied (they come back empty), and the local card's record is committed again (CommitAgain) to cut its picks. */
static void Recount(Panel* p)
{
    uint32_t was = p->extra;
    p->extra = g_extra;
    p->rows = (PanelSlots(p) - 1) / PER_ROW;
    for (uint32_t k = p->extra; k < was; k++)
        if (Get32(Extra(p, k) + WIDGET_TYPE) != 0) widget_set_type(Extra(p, k), 0);
    if (p->focus >= (int)p->extra) UnfocusExtra(p);
    p->hover = -1;
    LOG_ONCE(LOG_FOLD, "panel %p: %u -> %u extra slots on the open card", (void*)p->panel, was, p->extra);
    const uint8_t* loadout = (const uint8_t*)(uintptr_t)Get64(p->panel + PANEL_SHOWN);
    uint8_t* card = p->panel - CARD_PANEL;
    if (p->extra < was && commit_broadcast != NULL && loadout != NULL && LocalRecord(loadout) &&
        Get64(card + CARD_RECORD) == (uint64_t)(uintptr_t)loadout)
        g_commit_card = card;
    PlaceSlots(p, p->pick_row);
    SyncState(p);
    SyncFold(p);
}

static void ToggleFold(Panel* p)
{
    p->folded = !p->folded;
    play_sound(0, SOUND_SELECT);
    LOG_ONCE(LOG_FOLD, "fold strip of panel %p: %s", (void*)p->panel, p->folded ? "folded" : "unfolded");
    SyncFold(p);
}

static int Pressed(const uint8_t* input, uint64_t action)
{
    return input[32u * input_index(action) + INPUT_ENTRIES] != 0;
}

static const uint8_t* InputModes(void) { return *(const uint8_t* const*)(game + RVA_G_INPUT_MODE); }

/* ---- hooks ------------------------------------------------------------------------------------------------------- */

static int g_in_broadcast;     /* inside that commit */

static uint32_t BuildPanel(uint8_t* panel)
{
    uint32_t result = g_build_panel(panel);
    Panel* p = FindPanel(panel);
    if (p == NULL) p = AddPanel(panel); /* (at 4 too: its entry says it was built at 4) */
    if (p != NULL) p->built = p->failed = p->strip_ok = 0; /* the build reset the panel's children: link the extras again */
    if (p != NULL) /* nothing of the old screen's has the focus (BuildExtras sets these too, but not for a card at 4) */
    {
        p->focus = p->hover = p->pick_row = -1;
        p->strip_focus = p->strip_hover = 0;
    }
    if (p != NULL) p->remote_seen = 0xFFFFFFFFu;           /* and another player's card fills again */
    if (p != NULL) p->build_extra = g_extra;              /* the count this card keeps until its next build */
    g_commit_card = NULL; /* one asked for on the screen before waits for this screen's refresh */
    ReadyPanel(panel, "panel build");
    return result;
}

/* ---- the count's changes on the local card ----------------------------------------------------------------------- */

/* The loadout record keeps what was committed into it. When the count went down, the local card's record may hold more
 * picks after the first four than the card has slots: they would go to the mission without the player ever seeing
 * them. The local card is then committed again, as the game does after a pick (LobbyCard_CommitAndBroadcast: the
 * card's slots into its record, and the loadout to the other players), at the card's next hover, and the picks past
 * the count are gone (a slot taken away is emptied; it comes back empty). The profile keeps its own copy until the
 * player's next pick saves it, and the next loadout screen cuts that again. */

static int LocalRecord(const uint8_t* loadout)
{
    uint64_t peer = RecordPeer(loadout), local = LocalPeer();
    return peer != 0 && peer == local;
}

/* After a refresh that ran. A card the hooks did not see built is left as it is. */
static void CheckCount(uint8_t* panel, const uint8_t* loadout)
{
    if (commit_broadcast == NULL || loadout == NULL || g_in_broadcast) return;
    Panel* p = FindPanel(panel);
    if (p == NULL || (!p->built && p->build_extra != 0)) return; /* not seen built, or its extras failed: as it is */
    uint8_t* card = panel - CARD_PANEL;
    if (Get64(card + CARD_RECORD) != (uint64_t)(uintptr_t)loadout) return; /* not the record the commit writes */
    if (RecordPeer(loadout) == 0)
    {
        LOG_ONCE(LOG_TRIM, "panel %p: its record %p names no player; a lower count is not cut down here", (void*)panel,
                 (const void*)loadout);
        return;
    }
    if (!LocalRecord(loadout)) return; /* another player's card */
    uint32_t limit = p->built ? p->extra : 0, index[MAX_EXTRA];
    uint32_t found = ExtraEntries(loadout, index, NULL, MAX_EXTRA);
    if (found <= limit) return;
    LOG_ONCE(LOG_TRIM, "panel %p: its record %p holds %u picks after the first four, the card has %u slots for them: "
             "committed again", (void*)panel, (const void*)loadout, found, limit);
    g_commit_card = card;
}

/* The card's commit again, at its hover (inside the card's update, as the picker's own commit is). */
static void CommitAgain(uint8_t* panel)
{
    uint8_t* card = panel - CARD_PANEL;
    if (g_commit_card != card) return;
    g_commit_card = NULL;
    g_in_broadcast = 1;
    commit_broadcast(card, -1);
    g_in_broadcast = 0;
    LOG_ONCE(LOG_TRIM, "panel %p: committed again for the count (%u slots)", (void*)panel, g_slots);
}

static void Refresh(uint8_t* panel, uint8_t* loadout, uint8_t expanded, uint8_t force)
{
    /* The refresh returns early when nothing changed; then the extras are up to date too, once they exist. */
    Panel* known = FindPanel(panel);
    int runs = force || known == NULL || !known->built || Get64(panel + PANEL_SHOWN) != (uint64_t)(uintptr_t)loadout ||
               panel[PANEL_EXPANDED] != expanded;
    /* Shown for the first time, the game puts the focus on its first slot itself (without SetFocus). */
    if (known != NULL && known->built && Get64(panel + PANEL_SHOWN) == 0 && (known->focus >= 0 || known->strip_focus))
    {
        if (known->focus >= 0) SetState(Extra(known, (uint32_t)known->focus), STATE_FOCUS, 0);
        known->focus = -1;
        known->strip_focus = 0;
        StripDraw(known);
    }
    g_refresh(panel, loadout, expanded, force);
    if (!runs)
    {
        SyncFold(known); /* folded or unfolded on another card, or by the picker */
        return;
    }
    Panel* p = ReadyPanel(panel, "first refresh");
    if (p != NULL)
    {
        SyncFold(p);
        FitPanel(p); /* the refresh set the game's height again */
        FillExtras(p, loadout);
    }
    CheckCount(panel, loadout);
}

/* Appends entries for the given types, each with the uses the game's commit gives it (base + ship upgrades), up to
 * `slots` entries in all. */
static uint32_t AppendTypes(uint8_t* loadout, uint32_t count, const uint32_t* types, uint32_t n, uint32_t slots)
{
    for (uint32_t first = 0; first < n && count < slots; first += GAME_SLOTS)
    {
        int any = 0;
        for (uint32_t i = 0; i < GAME_SLOTS; i++)
        {
            uint32_t type = first + i < n ? types[first + i] : 0;
            Put32(g_fake_panel + COMMIT_TYPES + i * WIDGET_SIZE, type);
            any |= type != 0;
        }
        if (!any) continue;
        memcpy(g_scratch, loadout, LOADOUT_SIZE);
        g_commit(g_fake_panel, g_scratch);
        uint32_t made = Get32(g_scratch + LOADOUT_COUNT);
        for (uint32_t i = 0; i < made && i < GAME_SLOTS && count < slots; i++, count++)
            memcpy(loadout + LOADOUT_SLOTS + count * LOADOUT_SLOT, g_scratch + LOADOUT_SLOTS + i * LOADOUT_SLOT,
                   LOADOUT_SLOT);
    }
    return count;
}

static void* Commit(uint8_t* panel, uint8_t* loadout)
{
    /* The game's commit wipes the record's entries. Keep the extra ones first, in case this panel has no extra slots
     * to take them from (they would be lost from the profile at the next save otherwise). */
    uint32_t index[MAX_EXTRA], saved = 0, before = 0;
    if (loadout != NULL)
    {
        saved = ExtraEntries(loadout, index, &before, MAX_EXTRA);
        for (uint32_t k = 0; k < saved; k++)
            memcpy(g_saved + k * LOADOUT_SLOT, loadout + LOADOUT_SLOTS + index[k] * LOADOUT_SLOT, LOADOUT_SLOT);
    }

    void* result = g_commit(panel, loadout);
    if (loadout == NULL) return result;
    uint32_t count = Get32(loadout + LOADOUT_COUNT), game_count = count;
    if (count > LOADOUT_MAX) return result;

    Panel* p = FindPanel(panel);
    const char* from;
    uint32_t limit; /* the picks after the first four the record keeps */
    if (p != NULL && p->built)
    {
        uint32_t types[MAX_EXTRA];
        for (uint32_t k = 0; k < p->extra; k++) types[k] = Get32(Extra(p, k) + WIDGET_TYPE);
        count = AppendTypes(loadout, count, types, p->extra, PanelSlots(p));
        limit = p->extra;
        from = "the extra slots";
    }
    else
    {
        /* as many as the card's count at its build allows (none at 4: the card is the game's), or the count now for a
         * card the hooks did not see built */
        uint32_t allowed = p != NULL ? p->build_extra : g_extra;
        limit = 0;
        for (uint32_t k = 0; k < saved && k < allowed && count < GAME_SLOTS + allowed; k++, count++, limit++)
            memcpy(loadout + LOADOUT_SLOTS + count * LOADOUT_SLOT, g_saved + k * LOADOUT_SLOT, LOADOUT_SLOT);
        from = "the record (no extra slots on this panel)";
    }
    /* The lobby broadcast commits into a copy of its own first and packs that copy into lists of 16 without a check:
     * the copy gets the first 16 (the card's own record, its second commit, keeps them all). */
    const NT_TIB* tib = (const NT_TIB*)NtCurrentTeb();
    int on_stack = (uintptr_t)loadout >= (uintptr_t)tib->StackLimit && (uintptr_t)loadout < (uintptr_t)tib->StackBase;
    if (count > GAME_LIST_MAX && (on_stack || (uintptr_t)__builtin_return_address(0) == game + RVA_BROADCAST_RETURN))
    {
        memset(loadout + LOADOUT_SLOTS + GAME_LIST_MAX * LOADOUT_SLOT, 0, (size_t)(count - GAME_LIST_MAX) * LOADOUT_SLOT);
        LOG_ONCE(LOG_GUARD, "lobby broadcast: its copy %p gets the first 16 of %u", (void*)loadout, count);
        count = GAME_LIST_MAX;
    }
    Put32(loadout + LOADOUT_COUNT, count);
    if (count > game_count)
    {
        char list[MAX_EXTRA * 24] = "";
        for (uint32_t j = game_count; j < count; j++)
        {
            char one[24];
            wsprintfA(one, " %u:%u", Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT),
                      Get32(loadout + LOADOUT_SLOTS + j * LOADOUT_SLOT + 4));
            lstrcatA(list, one);
        }
        LOG_ONCE(LOG_COMMIT, "commit panel %p into %p: %u before, the game wrote %u, %u after, from %s; type:uses%s",
                 (void*)panel, (void*)loadout, before, game_count, count, from, list);
    }
    return result;
}

/* Any focus change the game makes takes the focus off the extra slot or the strip. */
static uint64_t HookSetFocus(uint8_t* panel, uint32_t index)
{
    Panel* p = FindPanel(panel);
    if (p != NULL) UnfocusExtra(p);
    return g_set_focus(panel, index);
}

/* The mouse: after the game's own test of its widgets, the same test of the extra slots. With the virtual cursor the
 * game only draws hover (no index); so do the extra slots. The strip is tested the way the game tests the booster box
 * (a box of its own too), on the local player's card only. While the strip waits for its layout it keeps the hover
 * it had: drawing it hovered changes its frame, and with it the strip would lose the hover that changed it. */
static uint64_t Hover(uint8_t* panel, uint64_t unused, uint8_t cursor_off)
{
    uint64_t result = g_hover(panel, unused, cursor_off);
    if (g_commit_card != NULL) CommitAgain(panel);
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built) return result;
    if (p->extra != g_extra) Recount(p);
    SyncState(p);
    RemoteCards(p);
    int mouse_path = !(InputModes()[MODE_VIRTUAL_CURSOR] || cursor_off);
    uint8_t* cursor = *(uint8_t**)(game + RVA_G_CURSOR) + CURSOR;
    p->hover = -1;
    for (uint32_t k = 0; k < p->extra; k++)
    {
        uint8_t* w = Extra(p, k);
        if (mouse_path)
        {
            if (is_hovered(w)) p->hover = (int)k;
        }
        else
            SetState(w, STATE_HOVER, !cursor_off && cursor_over(cursor, w, 0));
    }
    if (p->strip_ok)
    {
        /* another player's card takes no input of the game's: its strip is tested with the mouse whenever it is in use,
         * and its click read here (a press of the left button while over it) */
        int local = panel[PANEL_EXPANDED] != 0;
        int can = local ? !cursor_off : InputModes()[MODE_MOUSE] && !InputModes()[MODE_VIRTUAL_CURSOR];
        int over = can && p->pick_row < 0 &&
                   ((Get32(p->strip + NODE_FLAGS) & NODE_UNPLACED) != 0 ? p->strip_hover :
                    cursor_over(cursor, p->strip, 0));
        if (over != p->strip_hover)
        {
            if (over) play_sound(0, SOUND_MOVE); /* the sound a slot plays as the mouse comes onto it (0x18936D0) */
            p->strip_hover = over;
            StripDraw(p);
        }
        if (!local)
        {
            int down = GameFocused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && !p->click_was && over) ToggleFold(p);
            p->click_was = down;
        }
    }
    if (p->ctl_shown) CtlUpdate(p, cursor, cursor_off);
    SyncFold(p); /* after the tests: they set a slot's state, and with it its alpha */
    return result;
}

/* Rows: down from the game's four into the rows under them and back up, the same column; left and right along a row
 * of extra slots (off the card at its ends, as from the game's row). The strip is under the last slot of every column
 * that is shown: down to it, up from it into the column the focus came down, and off the card to its left and right.
 * NAV_PASS: the game's own handling. */
#define NAV_PASS 0xFFu
static uint64_t RowNav(Panel* p, int32_t dir)
{
    uint8_t* panel = p->panel;
    int folded = Folded(p);
    if (p->strip_focus)
    {
        if (dir == NAV_DOWN) return 0; /* nothing under it */
        if (dir == NAV_TO_EQUIPMENT)
        {
            uint32_t col = p->strip_column;
            play_sound(0, SOUND_MOVE);
            uint32_t last = PanelSlots(p) - 1;
            if (!folded) /* the column's last slot that can take the focus */
                for (uint32_t slot = last - (last - col) % PER_ROW; slot >= GAME_SLOTS; slot -= PER_ROW)
                    if (!Locked(Extra(p, slot - GAME_SLOTS)))
                    {
                        FocusExtra(p, (int)(slot - GAME_SLOTS));
                        return NAV_MOVED;
                    }
            UnfocusExtra(p);
            g_set_focus(panel, col);
            return NAV_MOVED;
        }
        if (dir == NAV_LEFT || dir == NAV_RIGHT)
        {
            play_sound(0, SOUND_MOVE);
            UnfocusExtra(p);
            g_set_focus(panel, 0xFFFFFFFFu);
            return dir == NAV_RIGHT ? NAV_LEAVE_RIGHT : NAV_LEAVE_LEFT;
        }
        return NAV_PASS;
    }
    if (p->focus < 0)
    {
        uint32_t focus = Get32(panel + PANEL_FOCUS);
        if (dir != NAV_DOWN || focus >= GAME_SLOTS) return NAV_PASS;
        uint32_t k = focus + PER_ROW - GAME_SLOTS; /* the slot under it */
        if (!folded && k < p->extra && !Locked(Extra(p, k)))
        {
            play_sound(0, SOUND_MOVE);
            FocusExtra(p, (int)k);
            return NAV_MOVED;
        }
        if (!p->strip_ok) return NAV_PASS;
        play_sound(0, SOUND_MOVE);
        p->strip_column = focus;
        FocusStrip(p);
        return NAV_MOVED;
    }
    uint32_t slot = GAME_SLOTS + (uint32_t)p->focus, col = slot % PER_ROW;
    if (dir == NAV_DOWN || dir == NAV_TO_EQUIPMENT)
    {
        int up = dir == NAV_TO_EQUIPMENT;
        if (!up && slot + PER_ROW >= PanelSlots(p)) /* the column's last slot */
        {
            if (!p->strip_ok) return 0;
            play_sound(0, SOUND_MOVE);
            p->strip_column = col;
            FocusStrip(p);
            return NAV_MOVED;
        }
        play_sound(0, SOUND_MOVE);
        if (up && slot < 2 * PER_ROW) /* the row under the game's four: up into them */
        {
            UnfocusExtra(p);
            g_set_focus(panel, col);
        }
        else
            FocusExtra(p, (int)(up ? slot - PER_ROW : slot + PER_ROW) - (int)GAME_SLOTS);
        return NAV_MOVED;
    }
    if (dir == NAV_LEFT || dir == NAV_RIGHT)
    {
        int right = dir == NAV_RIGHT;
        int edge = right ? (col + 1 == PER_ROW || slot + 1 >= PanelSlots(p)) : col == 0;
        play_sound(0, SOUND_MOVE);
        if (!edge)
        {
            FocusExtra(p, p->focus + (right ? 1 : -1));
            return NAV_MOVED;
        }
        UnfocusExtra(p);
        g_set_focus(panel, 0xFFFFFFFFu);
        return right ? NAV_LEAVE_RIGHT : NAV_LEAVE_LEFT;
    }
    return NAV_PASS;
}

/* Clicks on an extra slot and on the strip, the select button on the strip, and the controller's way into and along
 * them (RowNav). The game takes the select button the same way: on the local player's card, the mouse's on what it
 * is over and the controller's on what has the focus. NAV_MOVED is its "handled, nothing to open". */
static uint64_t Nav(uint8_t* panel, uint8_t* input, uint64_t unused, uint8_t nav_on)
{
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built) return g_nav(panel, input, unused, nav_on);
    if (panel[PANEL_EXPANDED] && Pressed(input, ACTION_SELECT))
    {
        int mouse = InputModes()[MODE_MOUSE];
        if (mouse && p->hover >= 0)
        {
            play_sound(0, SOUND_SELECT);
            FocusExtra(p, p->hover);
            LOG_ONCE(LOG_PICK, "click on extra slot %d", p->focus + (int)GAME_SLOTS + 1);
            return NAV_OPEN_CLICK;
        }
        if (p->strip_ok && p->pick_row < 0 && (mouse ? p->strip_hover : p->strip_focus))
        {
            ToggleFold(p);
            return NAV_MOVED;
        }
        if (mouse && p->ctl_shown && CtlClick(p)) return NAV_MOVED;
    }
    if (nav_on)
    {
        uint64_t moved = RowNav(p, nav_dir(input));
        if (moved != NAV_PASS) return moved;
    }
    /* The rest (the select button with an extra slot focused: the game sees its slot 4 focused, opens the picker in
     * stratagem mode, and OpenPicker below retargets it). */
    return g_nav(panel, input, unused, nav_on);
}

static double OpenPicker(uint8_t* screen, uint64_t unused)
{
    /* The focused extra slot from before the call: the open itself may touch the card's focus. */
    Panel* p = FindPanel(LocalCard(screen) + CARD_PANEL);
    int focus = p != NULL && p->built ? p->focus : -1;
    double result = g_open_picker(screen, unused);
    if (focus >= 0 && Get32(screen + SCREEN_PICKER_MODE) == PICKER_STRATAGEMS)
    {
        Put32(screen + SCREEN_PICKER_SLOT, GAME_SLOTS + (uint32_t)focus);
        if (p->focus != focus) FocusExtra(p, focus);
        LOG_ONCE(LOG_PICK, "picker opened on extra slot %d", focus + (int)GAME_SLOTS + 1);
    }
    SyncPickLayout(screen);
    return result;
}

static uint8_t PickerInput(uint8_t* screen, uint64_t input)
{
    uint8_t* outer = g_picking_screen;
    int outer_picked = g_picked;
    g_picking_screen = screen;
    g_picked = 0;
    uint8_t result = g_picker_input(screen, input);
    g_picking_screen = outer;
    g_picked = outer_picked;
    SyncPickLayout(screen); /* a pick may have moved the picker on to another row's slot */
    return result;
}

/* A pick into slot 5+: into the extra widget (the commit that follows puts it in the record). The game's network
 * message for one slot is not sent for these; the commit's caller sends the whole loadout. */
static void SetSlot(uint8_t* card, uint32_t slot, uint32_t stable)
{
    if (g_picking_screen != NULL) g_picked = 1;
    Panel* p = slot < GAME_SLOTS ? NULL : FindPanel(card + CARD_PANEL);
    if (slot < GAME_SLOTS || slot >= (p != NULL && p->built ? PanelSlots(p) : g_slots))
    {
        g_set_slot(card, slot, stable); /* the game's own, which ignores slot 4 and up */
        return;
    }
    if (p == NULL || !p->built) return;
    /* The picker never sets a locked slot, nor stable id 0; another mod calling the setter (a preset) might: a locked
     * slot stays empty, and 0 empties the slot, as the refresh does with type 0. */
    uint8_t* w = Extra(p, slot - GAME_SLOTS);
    if (Locked(w)) return;
    uint32_t type = stable != 0 ? stable_to_type(stable) : 0;
    widget_set_type(w, type);
    LOG_ONCE(LOG_PICK, "slot %u set to type %u (stable id %u)", slot + 1, type, stable);
}

/* After a pick the game moves on to an empty one of its four, or closes the picker when they are full: then move on
 * to an empty extra slot instead. Not the back button's close (no slot was set), nor another view of the card. */
static uint64_t ClosePicker(uint8_t* screen, uint64_t unused)
{
    uint8_t* card = LocalCard(screen);
    if (screen == g_picking_screen && g_picked && Get32(screen + SCREEN_PICKER_MODE) == PICKER_STRATAGEMS &&
        Get32(card + CARD_MODE) == 0)
    {
        Panel* p = FindPanel(card + CARD_PANEL);
        if (p != NULL && p->built)
            for (uint32_t k = 0; k < p->extra; k++)
            {
                uint8_t* w = Extra(p, k);
                if (Get32(w + WIDGET_TYPE) != 0 || Locked(w)) continue;
                Put32(screen + SCREEN_PICKER_SLOT, GAME_SLOTS + k);
                p->folded = 0; /* the picks from here on are in the rows the fold hides: show them */
                FocusExtra(p, (int)k);
                LOG_ONCE(LOG_PICK, "picker moves on to extra slot %u", k + GAME_SLOTS + 1);
                SyncPickLayout(screen);
                return 0;
            }
    }
    uint64_t result = g_close_picker(screen, unused);
    SyncPickLayout(screen);
    return result;
}

/* ---- pages ------------------------------------------------------------------------------------------------------- */

/* The in-mission list never holds more than 16: the game's own entries (mission stratagems, linked ones like Eagle
 * Rearm, whatever it adds during the mission) stay in it, and the picks take turns in it a page at a time (slots 1..k,
 * then k+1..2k, ...; k = 16 - the game's entries at ready-up). A pick's uses and cooldown live in its own entry, so a
 * pick out of the list keeps them here (its cooldown is an end time: it runs on). The page changes with the keys while
 * the list is open. A stratagem in hand stays in the list through a change (see "the stratagem in hand"); only when it
 * finds no row there does the page change by itself, to the one that holds it. */
#define MAX_ITEMS (MAX_SLOTS + GAME_LIST_MAX)
typedef struct
{
    int active;                   /* a loadout's picks went to the mission and were found again in its record */
    int paged;                    /* its list has been in pages (more than one page, or an entry taken in) */
    uint32_t picks;               /* the loadout's picks: items 0..picks-1 */
    uint32_t items;               /* the picks, then the entries taken in during the mission (page_added) */
    uint32_t per_page, pages, page;
    uint32_t in_record;           /* the picks the record went to the mission with (page 1 at ready-up) */
    int checked;                  /* those picks were seen in the local player's list (the record was this player's) */
    uint32_t fixed_types[GAME_LIST_MAX], fixed; /* the game's entries at ready-up: on every page */
    uint8_t fresh[MAX_ITEMS][LOADOUT_SLOT]; /* each item's entry at ready-up (or when it was taken in) */
    uint8_t state[MAX_ITEMS][LOADOUT_SLOT]; /* its entry now (for the items in the list: as of the last page change) */
    uint8_t gone[MAX_ITEMS];      /* left the list during the mission (used up): not put back */
    uint8_t shown[MAX_ITEMS];     /* put in the list by the last page change (or at ready-up) */
    uint8_t held[MAX_ITEMS];      /* ... though not of the page shown: in hand, landing or still being called in (see
                                   * "the stratagem in hand") */
    uint64_t held_until[MAX_ITEMS]; /* GetTickCount64: a held item stays at least until then after it left the hand */
    uint8_t rearm[MAX_ITEMS];     /* spent, and its uses come back when its cooldown ends (see "uses that rearm") */
    /* parking: the game's entries taken out of the record at ready-up, each in the list only while it can be used */
    uint32_t parks;
    uint8_t park_fresh[GAME_LIST_MAX][LOADOUT_SLOT]; /* its entry at ready-up */
    uint8_t park_state[GAME_LIST_MAX][LOADOUT_SLOT]; /* its entry now (in the list: as of the last change) */
    uint8_t park_in[GAME_LIST_MAX];   /* put in the list by the last change */
    uint8_t park_gone[GAME_LIST_MAX]; /* left the list during the mission (used up) */
    uint8_t park_rearm[GAME_LIST_MAX]; /* spent, and its uses come back when its cooldown ends, as a pick's do */
    volatile uint8_t park_want[GAME_LIST_MAX]; /* the game would show it now (ParkAsk, in the HUD list's update) */
} Pager;
static Pager g_pager;
static int g_list_is_open;
static int g_refitting;           /* the page change under way is the update's own (room in the list), not the player's */
static int g_park_refit;          /* ... and only for the parked entries: the page stays as it is */
static volatile LONG g_in_mission; /* Tick saw the mission's state */

static uint32_t EntryType(const uint8_t* list, uint32_t i) { return Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT); }

/* The local player's id, as PlayerHistory entries hold it at +0 (0: none). */
static uint64_t LocalPeer(void)
{
    const uint8_t* network = *(const uint8_t* const*)(game + RVA_G_NETWORK);
    return network != NULL ? Get64(network + NETWORK_LOCAL_PEER) : 0;
}

/* The local player's in-mission list (the record layout), or NULL. */
static uint8_t* LocalList(void)
{
    uint8_t* history = *(uint8_t* const*)(game + RVA_G_HISTORY);
    uint64_t peer = LocalPeer();
    if (history == NULL || peer == 0) return NULL;
    uint32_t n = Get32(history + HISTORY_COUNT);
    for (uint32_t i = 0; i < n && i < HISTORY_MAX; i++)
    {
        uint8_t* entry = history + (size_t)i * HISTORY_STRIDE;
        if (Get64(entry) == peer) return entry + HISTORY_LIST;
    }
    return NULL;
}

static uint32_t PageFirst(uint32_t page) { return page * g_pager.per_page; }
static uint32_t PageEnd(uint32_t page)
{
    uint32_t end = (page + 1) * g_pager.per_page;
    return end < g_pager.items ? end : g_pager.items;
}

/* A stratagem a player can put in a loadout: a stable id, and the flag the loadout's own refresh shows a type by. The
 * mission's own (Reinforce, Resupply, Eagle Rearm, objective stratagems) are not. */
#define INFO_STABLE 4u
static int Selectable(uint32_t type)
{
    const uint8_t* info = Info(type);
    return info != NULL && Get32(info + INFO_STABLE) != 0 && (Get32(info + INFO_FLAGS) & 2) != 0;
}

/* ---- parking ------------------------------------------------------------------------------------------------------ */

/* A mission with many objectives (HellForge's level 11 is two missions in one) starts with all its objectives'
 * stratagems in the list: 11 of the game's own entries, and so 5 rows for the picks. The game shows and takes such an
 * entry only where it can be used (RVA_AVAILABLE: in its objective's area, mostly), and never adds or removes it. So,
 * from PARK_FROM entries of the game's on, those are parked: taken out of the record at ready-up and kept here with
 * their state, like a pick on another page. The HUD list's update asks the game about each (ParkAsk); one that can be
 * used goes back in the list, after the page's picks (so no pick's row moves), and out again when it can't. They take
 * the rows a page leaves free first (LIST_SPARE); a page gets smaller only when more of them are in at once.
 *
 * Never parked: what a loadout can hold (a level's own stratagem, like level 11's FRV), and the entries the game finds
 * by type by itself or that the player expects on every page: */
static int Parkable(uint32_t type)
{
    switch (type)
    {
    case 124u: /* Reinforce */
    case 123u: /* (its other kind: 0x66A1440 knows both) */
    case 145u: /* SOS Beacon */
    case 33u:  /* Resupply */
    case 128u: /* Upload Discovery */
    case 49u:  /* Eagle Rearm: the game starts it by itself when the Eagles are spent */
        return 0;
    }
    return Info(type) != NULL && !Selectable(type);
}

/* The parked entries that are in the list: each one's row (or -1), by type among the rows not taken, which it takes.
 * Returns how many. */
static uint32_t FindParks(const uint8_t* list, uint32_t n, uint8_t* taken, int* row)
{
    uint32_t in = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        row[c] = -1;
        if (g_pager.park_gone[c]) continue;
        uint32_t type = Get32(g_pager.park_state[c]), i = 0;
        while (i < n && (taken[i] || Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        row[c] = (int)i;
        in++;
    }
    return in;
}

/* A parked entry that was put in the list and is not there any more was used up, as a pick is. Not when the list was
 * full: then an entry appended since has its row (the game's appends write over row 16), and it is still this mod's to
 * put back, as it was at the last change. */
static int ParkUsedUp(uint32_t c, const int* row, uint32_t n)
{
    return g_pager.park_in[c] && row[c] < 0 && n < GAME_LIST_MAX;
}

/* A parked entry is not where the game would have it now (in the list or out of it). */
static int ParkPending(void)
{
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.park_gone[c] && (g_pager.park_want[c] != 0) != (g_pager.park_in[c] != 0)) return 1;
    return 0;
}

/* The list against the pages. Its entries are the items in it, the game's own from ready-up, and whatever was added
 * since (by the mission, or by another mod such as P.S.S.). With page_added, an added loadout stratagem is taken in as
 * an item after the picks, so it is in the pages like them; anything else stays on every page. A page is as many items
 * as fit beside the entries that stay, less LIST_SPARE rows left free for the next addition, so the pages are counted
 * again from the list as it is now. Returns the page's items in the list (not those held from another page, which are
 * in the rows the page leaves free). */
static uint32_t FitPages(const uint8_t* list)
{
    uint32_t n = Get32(list + LOADOUT_COUNT);
    if (n > GAME_LIST_MAX || g_pager.per_page == 0) return 0;
    uint8_t taken[GAME_LIST_MAX] = { 0 };
    uint32_t ours = 0, held = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        ours++;
        if (g_pager.held[k]) held++;
    }
    /* the parked entries in the list are neither the picks' nor entries that stay; those the game would show now
     * get rows whether they are in yet or not */
    int park_row[GAME_LIST_MAX];
    uint32_t parked_in = FindParks(list, n, taken, park_row), wanted = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (!g_pager.park_gone[c] && g_pager.park_want[c] && !ParkUsedUp(c, park_row, n)) wanted++;
    uint32_t fixed_types[GAME_LIST_MAX];
    memcpy(fixed_types, g_pager.fixed_types, sizeof fixed_types);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i]) continue;
        const uint8_t* e = list + LOADOUT_SLOTS + i * LOADOUT_SLOT;
        uint32_t type = Get32(e), j = 0, k = 0;
        while (j < g_pager.fixed && fixed_types[j] != type) j++;
        if (j < g_pager.fixed) { fixed_types[j] = 0xFFFFFFFFu; continue; }
        g_pager.paged = 1; /* something was added: from here on the pages leave rows free for the next */
        if (!g_page_added || !Selectable(type)) continue;
        /* an item out of the list that was added again (P.S.S. after a change of players) is that item; else a new one */
        while (k < g_pager.items && (g_pager.shown[k] || g_pager.gone[k] || Get32(g_pager.state[k]) != type)) k++;
        if (k == g_pager.items)
        {
            if (g_pager.items >= MAX_ITEMS) continue;
            g_pager.items++;
            memcpy(g_pager.fresh[k], e, LOADOUT_SLOT);
            g_pager.gone[k] = 0;
            LOG_ONCE(LOG_PAGE, "pages: type %u in row %u was added to the list: item %u, in the pages after the picks", type,
                     i + 1, k + 1);
        }
        memcpy(g_pager.state[k], e, LOADOUT_SLOT);
        g_pager.shown[k] = 1;
        taken[i] = 1;
        ours++;
        g_pager.paged = 1;
    }
    uint32_t others = n - ours - parked_in, room = GAME_LIST_MAX - others;
    /* a loadout that fits and has had nothing added keeps its one page, with whatever rows are free */
    uint32_t spare = g_pager.paged ? LIST_SPARE : 0;
    if (wanted > spare) spare = wanted; /* the parked entries shown take the free rows first, then the page's */
    uint32_t per = room > spare ? room - spare : 1;
    uint32_t pages = (g_pager.items + per - 1) / per;
    if (pages == 0) pages = 1;
    if (per != g_pager.per_page || pages != g_pager.pages)
    {
        uint32_t first = PageFirst(g_pager.page);
        LOG_ONCE(LOG_PAGE, "pages: %u entries stay on every page, %u items: %u pages of %u now (%u of %u before)", others,
                 g_pager.items, pages, per, g_pager.pages, g_pager.per_page);
        g_pager.per_page = per;
        g_pager.pages = pages;
        g_pager.page = first / per;
        if (g_pager.page >= pages) g_pager.page = pages - 1;
    }
    if (pages >= 2) g_pager.paged = 1;
    return ours - held;
}

/* A list entry's fields past type (+0) and uses (+4): u64 times on the game's clock (microseconds). */
#define ENTRY_USES 4u
#define ENTRY_START 0x10u        /* its cooldown's start */
#define ENTRY_COOLDOWN_END 0x18u
#define ENTRY_CALL_END 0x20u     /* its call-in's end (set when it is used: now + the call-in time) */
#define CALL_HOLD_US 2000000ull  /* after a call-in ends its row flashes 1.5 s ("activating") */
#define TYPE_EAGLE_REARM 49u
#define INFO_LINKED 200u         /* u32: the type it brings along (an Eagle's is Eagle Rearm) */

static uint64_t g_view_until;    /* the HUD rows are logged until then, after a page change */

/* The game's clock, or 0 (without the Eagles' code, which checks where it is read). */
static uint64_t Now(void)
{
    if (!g_eagles_ok) return 0;
    const uint8_t* clock = *(const uint8_t* const*)(game + RVA_G_CLOCK);
    return clock != NULL ? Get64(clock + 0x18) : 0;
}

/* Being called in, or its row still flashing after: its row must keep showing it. */
static int CallingIn(const uint8_t* entry, uint64_t now)
{
    uint64_t end = Get64(entry + ENTRY_CALL_END);
    return now != 0 && end != 0 && now < end + CALL_HOLD_US;
}

/* The local player's list row named by the game's in-hand records (RVA_ARMED_QUERY), or -1. */
#define ARMED_COUNT 28u
#define ARMED_RECORDS 96u
#define ARMED_STRIDE 40u
#define ARMED_HOLD_MS 10000u     /* a record that holds a page change longer than this is not waited for */
static int ArmedRow(const uint8_t** record)
{
    *record = NULL;
    if (!g_eagles_ok) return -1;
    const uint8_t* system = *(const uint8_t* const*)(game + RVA_G_ARMED);
    if (system == NULL) return -1;
    uint32_t n = Get32(system + ARMED_COUNT);
    const uint8_t* records = *(const uint8_t* const*)(system + ARMED_RECORDS);
    uint64_t peer = LocalPeer();
    if (records == NULL || peer == 0 || n > 1024) return -1;
    for (uint32_t i = 0; i < n; i++)
    {
        const uint8_t* r = records + (size_t)i * ARMED_STRIDE;
        uint32_t row = Get32(r + 24);
        if (Get64(r + 16) == peer && r[1] == 0 && row < GAME_LIST_MAX) { *record = r; return (int)row; }
    }
    return -1;
}

/* ---- the stratagem in hand --------------------------------------------------------------------------------------- */

/* What the game ties to a list row past the frame it reads it in (research/page-change-findings.md):
 *   in hand: the in-hand record names the row (RVA_HAND_SET). The HUD shows that row as the one in hand and the input
 *     keeps it from being taken again, whatever entry is in it;
 *   thrown: the ball carries {type, row} to its activation (RVA_ACTIVATE) or to its end without one (RVA_BALL_ENDED);
 *   called in: nothing. The uses, the cooldown and the call-in's end are in the entry and move with it, and the HUD
 *     row works out "being called in" from its entry every frame. It only holds that state for 1.5 s after the
 *     call-in's end (row + ROW_FLASH), whatever entry it shows then.
 * So a page change needs no holding back (page_lock = off): the entry in hand stays in the list, in a row the page
 * leaves free (it is "held"), and the record is pointed at the row it is in now; the ball's row is pointed at its
 * type's entry when the game uses it, the entry put in the list again first if it is out; and the rows whose entry
 * changed lose their flash. A held entry stays until it has landed and been called in, then leaves the list again.
 * With page_lock = on none of this runs: a change waits, as it did before 0.2.0. */
#define ARMED_TYPE 8u
#define ARMED_PEER 16u
#define ARMED_ROW 24u
#define ARMED_TWINS 80u
#define TWIN_STRIDE 76u
#define TWIN_ROW 4u
#define TWIN_PLAYER 8u
#define HELD_GRACE_MS 6000u      /* a held entry stays this long after it left the hand: the throw's flight */
#define FLASH_LIVE_MS 300u       /* how long the HUD lists' updates clear the flash of the rows that changed */
#define HAND_SETTLE_MS 200u      /* an in-hand record naming a row that holds another entry is believed after this */

typedef struct { uint8_t* record; uint8_t* twin; uint32_t type, row; } Hand;

static int Following(void) { return !g_page_lock && g_follow_ok; }

/* The local player's in-hand record: 1 when a stratagem is in hand. */
static int HandOf(Hand* hand)
{
    memset(hand, 0, sizeof *hand);
    if (!g_follow_ok) return 0;
    uint8_t* system = *(uint8_t* const*)(game + RVA_G_ARMED);
    if (system == NULL) return 0;
    uint32_t n = Get32(system + ARMED_COUNT);
    uint8_t* records = *(uint8_t* const*)(system + ARMED_RECORDS);
    uint8_t* twins = *(uint8_t* const*)(system + ARMED_TWINS);
    uint64_t peer = LocalPeer();
    if (records == NULL || peer == 0 || n > 1024) return 0;
    for (uint32_t i = 0; i < n; i++)
    {
        uint8_t* r = records + (size_t)i * ARMED_STRIDE;
        uint32_t type = Get32(r + ARMED_TYPE), row = Get32(r + ARMED_ROW);
        if (Get64(r + ARMED_PEER) != peer || r[1] != 0 || row >= GAME_LIST_MAX || type == 0) continue;
        hand->record = r;
        hand->type = type;
        hand->row = row;
        uint8_t* twin = twins != NULL ? twins + (size_t)i * TWIN_STRIDE : NULL;
        if (twin != NULL && Get32(twin) == type)
        {
            hand->twin = twin;
            g_local_player = Get32(twin + TWIN_PLAYER);
        }
        return 1;
    }
    return 0;
}

/* The last write to the in-hand record, looked at again an update later (does the game keep it?). */
static struct { int pending; uint32_t type, row; int twin; } g_hand_moved;

/* Points the in-hand record at row `to`, where its entry is now. Only the record this mod expects: the local player's,
 * of that type, naming `from`. The twin (what the thrown ball may take its row from) follows when it names `from`
 * too; either way the ball's row is looked up again by type when the game uses it. */
static int HandMove(uint32_t type, uint32_t from, uint32_t to, uint32_t count, const char* why)
{
    Hand hand;
    if (to >= count || to >= GAME_LIST_MAX || !HandOf(&hand) || hand.type != type || hand.row != from) return 0;
    Put32(hand.record + ARMED_ROW, to);
    int twin = hand.twin != NULL && Get32(hand.twin + TWIN_ROW) == from;
    if (twin) Put32(hand.twin + TWIN_ROW, to);
    g_hand_moved.pending = 1;
    g_hand_moved.type = type;
    g_hand_moved.row = to;
    g_hand_moved.twin = twin;
    LOG_ONCE(LOG_HAND, "in hand: type %u's record now names row %u, where its entry is (it named row %u; %s)%s", type,
             to + 1, from + 1, why, twin ? "" : "; its twin was left as it is");
    return 1;
}

/* The rows whose entry changed: the HUD lists' updates clear their flash and linger for a moment (SettleRows). */
static volatile LONG g_flash_rows;
static volatile LONG64 g_flash_until; /* GetTickCount64 */

static int g_bring = -1;          /* an item the change under way puts in the list whatever the page: its stratagem is
                                   * about to be used by the game (landing, or its end without an activation) */

/* Puts page `to` in the list in place of the current one. The current page's picks are found in the list by type (in
 * order) and kept here; the rest of the list (the game's) stays as it is, and the new page's picks go after it, then
 * the entries held from other pages. 1: changed, 0: not possible, -1: held back.
 * Following a stratagem in hand, only a change that has no free row for the entry in hand is held back. Otherwise
 * (page_lock = on) a change that would move or replace an entry in hand or being called in is, unless forced. */
static int SwitchPage(uint32_t to, const char* why, int force)
{
    uint8_t* list = LocalList();
    if (list == NULL) LOG_ONCE(LOG_PAGE, "page change (%s): no list of the local player (id %llu)", why,
                               (unsigned long long)LocalPeer());
    if (list == NULL) return 0;
    uint32_t n = Get32(list + LOADOUT_COUNT);
    if (n > GAME_LIST_MAX) return 0;
    FitPages(list);
    if (to >= g_pager.pages) return 0;

    int follow = Following();
    ULONGLONG ms = GetTickCount64();
    uint64_t now = Now();
    Hand hand = { 0 };
    /* in hand, and its record names the row its entry is in (the update's FollowHand sees to it when not) */
    int in_hand = follow && HandOf(&hand) && hand.row < n && EntryType(list, hand.row) == hand.type;

    uint8_t keep[GAME_LIST_MAX][LOADOUT_SLOT];
    int keep_src[GAME_LIST_MAX]; /* each one's row in the list now */
    uint32_t kept = 0;
    uint8_t taken[GAME_LIST_MAX] = { 0 };
    uint8_t placed[MAX_ITEMS] = { 0 }; /* the items this change puts in the list */
    int found[MAX_ITEMS]; /* the items in the list now: where each is, or -1 (used up) */
    for (uint32_t k = 0; k < MAX_ITEMS; k++) found[k] = -1;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || EntryType(list, i) != type)) i++;
        if (i == n) continue; /* the game took it out (used up) */
        taken[i] = 1;
        found[k] = (int)i;
    }
    int park_row[GAME_LIST_MAX]; /* the parked entries in the list now: where each is, or -1 */
    FindParks(list, n, taken, park_row);
    for (uint32_t i = 0; i < n; i++)
    {
        if (taken[i]) continue;
        keep_src[kept] = (int)i;
        memcpy(keep[kept++], list + LOADOUT_SLOTS + i * LOADOUT_SLOT, LOADOUT_SLOT);
    }
    /* whose entry the in-hand record names: a pick's, or a parked entry's */
    int hand_item = -1, hand_park = -1;
    if (in_hand)
    {
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (found[k] == (int)hand.row) hand_item = (int)k;
        for (uint32_t c = 0; c < g_pager.parks; c++)
            if (park_row[c] == (int)hand.row) hand_park = (int)c;
    }
    /* the parked entries the game would show now: after the page, so that one coming or going moves no pick's row.
     * One in hand stays until it is thrown, though the game would not show it any more */
    uint8_t tail[GAME_LIST_MAX][LOADOUT_SLOT];
    int tail_src[GAME_LIST_MAX];
    uint8_t in_tail[GAME_LIST_MAX] = { 0 };
    uint32_t tails = 0;
    for (uint32_t c = 0; c < g_pager.parks && kept + tails < GAME_LIST_MAX; c++)
    {
        if (g_pager.park_gone[c] || (!g_pager.park_want[c] && (int)c != hand_park) || ParkUsedUp(c, park_row, n)) continue;
        tail_src[tails] = park_row[c];
        memcpy(tail[tails++], park_row[c] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)park_row[c] * LOADOUT_SLOT :
               g_pager.park_state[c], LOADOUT_SLOT);
        in_tail[c] = 1;
    }

    /* The items that go in the list, by what puts them there: 1 the page, 2 in hand, 3 asked for (g_bring), 4 held by
     * an earlier change and not done yet (still being called in, or just thrown). */
    uint8_t want[MAX_ITEMS] = { 0 };
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        /* a pick that was in the list and is not there any more was used up. Not when the list was full: then an entry
         * appended since has its row (the game's appends write over row 16), and it goes back in from its state here */
        if (g_pager.gone[k] || (g_pager.shown[k] && found[k] < 0 && n < GAME_LIST_MAX)) continue;
        if (k >= PageFirst(to) && k < PageEnd(to)) want[k] = 1;
        else if (!follow) continue;
        else if ((int)k == hand_item) want[k] = 2;
        else if ((int)k == g_bring) want[k] = 3;
        else if (g_pager.held[k] && found[k] >= 0 &&
                 (CallingIn(list + LOADOUT_SLOTS + (uint32_t)found[k] * LOADOUT_SLOT, now) || ms < g_pager.held_until[k]))
            want[k] = 4;
    }

    /* The game's entries first, as they are: they always stay. Then the page, after every entry that stays: the HUD
     * draws granted entries (the mission's, another mod's) before the picks, in the list's order, so with the page in
     * front of the game's trailing entries (an objective's stratagem, Eagle Rearm) an added stratagem on the page came
     * before them and they moved from page to page. Then the held entries, in the rows the page leaves free, and the
     * parked ones. */
    uint8_t out[GAME_LIST_MAX][LOADOUT_SLOT];
    int src[GAME_LIST_MAX]; /* each one's row in the list now, or -1 */
    uint8_t held[MAX_ITEMS] = { 0 };
    uint32_t count = 0, put = 0, held_in = 0, room = GAME_LIST_MAX - kept - tails;
    int no_row = 0; /* the entry in hand found no row */
    for (uint32_t i = 0; i < kept; i++)
    {
        src[count] = keep_src[i];
        memcpy(out[count++], keep[i], LOADOUT_SLOT);
    }
    for (uint8_t by = 1; by <= 4; by++)
        for (uint32_t k = 0; k < g_pager.items; k++)
        {
            if (want[k] != by) continue;
            if (put >= room)
            {
                if (by == 2) no_row = 1;
                continue;
            }
            /* a pick in the list comes from the list (its state here is as of the last change) */
            src[count] = found[k];
            memcpy(out[count++], found[k] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)found[k] * LOADOUT_SLOT : g_pager.state[k],
                   LOADOUT_SLOT);
            placed[k] = 1;
            put++;
            if (by > 1) { held[k] = 1; held_in++; }
        }
    for (uint32_t t = 0; t < tails && count < GAME_LIST_MAX; t++)
    {
        src[count] = tail_src[t];
        memcpy(out[count++], tail[t], LOADOUT_SLOT);
    }

    if (follow)
    {
        if (no_row && !force)
        {
            if (!g_refitting)
                LOG_ONCE(LOG_PAGE, "page change (%s) held back: type %u is in hand and page %u leaves no free row for it "
                         "(the game's %u, %u parked in, %u of the page)", why, hand.type, to + 1, kept, tails, put);
            return -1;
        }
    }
    else
    {
        /* the rows the game ties to a stratagem by their index: named by an in-hand record (which is not waited for
         * longer than ARMED_HOLD_MS, in case it outlives the throw), and those being called in, whose HUD row holds its
         * state for 1.5 s after */
        static ULONGLONG armed_since;
        static const uint8_t* stale;  /* a record not waited for any more, while it names the same row */
        static int stale_row = -1;
        const uint8_t* record = NULL;
        int armed = force ? -1 : ArmedRow(&record);
        if (!force && record == NULL) stale = NULL;
        if (armed >= 0 && record == stale && armed == stale_row) armed = -1;
        else if (armed >= 0 && armed_since != 0 && GetTickCount64() - armed_since > ARMED_HOLD_MS)
        {
            LOG_ONCE(LOG_PAGE, "page change (%s): row %d is still named in hand after %u ms; not waited for", why,
                     armed + 1, ARMED_HOLD_MS);
            stale = record;
            stale_row = armed;
            armed = -1;
        }
        for (uint32_t i = 0; i < n && !force; i++)
        {
            const uint8_t* e = list + LOADOUT_SLOTS + i * LOADOUT_SLOT;
            int calling = CallingIn(e, now);
            if ((!calling && (int)i != armed) || (i < count && Get32(out[i]) == Get32(e))) continue;
            if (calling) armed_since = 0;
            else if (armed_since == 0) armed_since = GetTickCount64();
            /* (the refit asks again every update: not logged) */
            if (!g_refitting)
                LOG_ONCE(LOG_PAGE, "page change (%s) held back: type %u in row %u is %s (call-in ends in %d ms)", why,
                         Get32(e), i + 1, calling ? "being called in" : "in hand",
                         (int)(((int64_t)Get64(e + ENTRY_CALL_END) - (int64_t)now) / 1000));
            return -1;
        }
        armed_since = 0;
    }

    uint32_t old_type[GAME_LIST_MAX];
    for (uint32_t i = 0; i < n; i++) old_type[i] = EntryType(list, i);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        if (found[k] < 0)
        {
            if (n < GAME_LIST_MAX) g_pager.gone[k] = 1; /* used up */
            else LOG_ONCE(LOG_PAGE, "pages: type %u lost its row in a full list; kept as it was at the last change",
                          Get32(g_pager.state[k]));
            continue;
        }
        memcpy(g_pager.state[k], list + LOADOUT_SLOTS + (uint32_t)found[k] * LOADOUT_SLOT, LOADOUT_SLOT);
    }
    memcpy(g_pager.shown, placed, sizeof g_pager.shown);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (held[k] && want[k] != 4) g_pager.held_until[k] = ms + HELD_GRACE_MS; /* in hand, or about to be used */
        if (held[k] && !g_pager.held[k])
            LOG_ONCE(LOG_HAND, "held: type %u of page %u stays in the list on page %u (%s)", Get32(g_pager.state[k]),
                     g_pager.per_page != 0 ? k / g_pager.per_page + 1 : 0, to + 1,
                     want[k] == 2 ? "in hand" : "about to be used");
        if (!held[k] && g_pager.held[k] && !placed[k])
            LOG_ONCE(LOG_HAND, "held: type %u is done and out of the list again", Get32(g_pager.state[k]));
    }
    memcpy(g_pager.held, held, sizeof g_pager.held);
    /* the parked entries, the same way: one in the list keeps its state from there, in or out */
    uint32_t parked_now = 0;
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        if (g_pager.park_gone[c]) continue;
        uint32_t type = Get32(g_pager.park_state[c]);
        if (park_row[c] >= 0)
            memcpy(g_pager.park_state[c], list + LOADOUT_SLOTS + (uint32_t)park_row[c] * LOADOUT_SLOT, LOADOUT_SLOT);
        else if (ParkUsedUp(c, park_row, n))
        {
            g_pager.park_gone[c] = 1;
            LOG_ONCE(LOG_PARK, "parking: type %u left the list (used up); not put back", type);
            continue;
        }
        else if (g_pager.park_in[c])
            LOG_ONCE(LOG_PARK, "parking: type %u lost its row in a full list; kept as it was at the last change", type);
        if (in_tail[c] != (park_row[c] >= 0))
            LOG_ONCE(LOG_PARK, "parking: type %u %s (page %u of %u, %u picks in, list %u -> %u)", type,
                     in_tail[c] ? "can be used: in the list" : "can't be used now: out of the list", to + 1, g_pager.pages,
                     put, n, count);
        g_pager.park_in[c] = in_tail[c];
        if (!in_tail[c]) parked_now++;
    }
    uint8_t* slots = list + LOADOUT_SLOTS;
    memcpy(slots, out, (size_t)count * LOADOUT_SLOT);
    if (count < n) memset(slots + count * LOADOUT_SLOT, 0, (size_t)(n - count) * LOADOUT_SLOT);
    Put32(list + LOADOUT_COUNT, count);
    g_pager.page = to;

    /* the rows that show another entry now must not keep the flash of the one before */
    LONG changed = 0;
    for (uint32_t i = 0; i < GAME_LIST_MAX; i++)
        if ((i < count ? Get32(out[i]) : 0) != (i < n ? old_type[i] : 0)) changed |= (LONG)1 << i;
    if (changed != 0)
    {
        InterlockedExchange64(&g_flash_until, (LONG64)(ms + FLASH_LIVE_MS));
        InterlockedOr(&g_flash_rows, changed);
    }
    /* the in-hand record follows its entry */
    if (in_hand)
    {
        uint32_t j = 0;
        while (j < count && src[j] != (int)hand.row) j++;
        if (j == count)
            LOG_ONCE(LOG_HAND, "in hand: type %u's entry (row %u) is out of the list after this change (%s)", hand.type,
                     hand.row + 1, why);
        else if (j != hand.row) HandMove(hand.type, hand.row, j, count, why);
    }
    if (g_park_refit) return 1; /* the same page, around a parked entry: its own lines above */
    LOG_ONCE(LOG_PAGE, "page %u of %u (%s): %u picks in (%u held from other pages), the game's %u kept, %u parked, list "
             "%u -> %u", to + 1, g_pager.pages, why, put, held_in, kept, parked_now, n, count);
    if (now != 0) g_view_until = now + 8000000ull;
    return 1;
}

/* Before a loadout goes to the mission, the game's systems add their entries: the mission's stratagems in front of the
 * picks, linked ones (Eagle Rearm) and others after. Over 16 in all, the picks past the first page come out of the
 * record into the pages. The additions are what is not a pick, found by type in the picks' order. Without room for a
 * page of at least MIN_PAGE, the last picks are left out instead (the old guard). */
static void Augment(uint8_t* record)
{
    uint32_t picks = record != NULL ? Get32(record + LOADOUT_COUNT) : 0;
    if (record == NULL || picks > MAX_SLOTS)
    {
        g_augment(record);
        /* not a loadout of this mod's: its first 16 at most go on (the player history takes no more) */
        uint32_t now = record != NULL ? Get32(record + LOADOUT_COUNT) : 0;
        if (now > GAME_LIST_MAX && now <= LOADOUT_MAX)
        {
            memset(record + LOADOUT_SLOTS + GAME_LIST_MAX * LOADOUT_SLOT, 0, (size_t)(now - GAME_LIST_MAX) * LOADOUT_SLOT);
            Put32(record + LOADOUT_COUNT, GAME_LIST_MAX);
            LOG_ONCE(LOG_GUARD, "record %p: %u entries after the game's additions; it keeps its first 16", (void*)record,
                     now);
        }
        return;
    }
    uint32_t pick_types[MAX_SLOTS];
    for (uint32_t j = 0; j < picks; j++) pick_types[j] = EntryType(record, j);
    g_augment(record);
    uint32_t after = Get32(record + LOADOUT_COUNT);
    if (after > LOADOUT_MAX) return;

    int pick_of[LOADOUT_MAX]; /* the entry's pick index, or -1 for the game's */
    uint32_t matched = 0;
    for (uint32_t i = 0; i < after; i++)
    {
        pick_of[i] = -1;
        if (matched < picks && EntryType(record, i) == pick_types[matched]) pick_of[i] = (int)matched++;
    }
    uint32_t added = after - matched;
    if (after <= GAME_LIST_MAX)
    {
        /* Every caller applies a loadout to the mission (ready-up, the game's rebuilds). One that fits goes as it is,
         * in one page; the pages start during the mission if other mods add theirs to the list (FitPages). */
        g_pager.active = 0;
        if (picks == 0 || matched != picks || added > GAME_LIST_MAX) return;
        memset(&g_pager, 0, sizeof g_pager);
        g_pager.picks = g_pager.items = g_pager.in_record = picks;
        g_pager.per_page = GAME_LIST_MAX - added > LIST_SPARE ? GAME_LIST_MAX - added - LIST_SPARE : 1;
        if (g_pager.per_page < picks) g_pager.per_page = picks; /* they are all in the list until FitPages counts */
        g_pager.pages = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + LOADOUT_SLOTS + i * LOADOUT_SLOT;
            if (pick_of[i] < 0) { g_pager.fixed_types[g_pager.fixed++] = Get32(e); continue; }
            memcpy(g_pager.fresh[pick_of[i]], e, LOADOUT_SLOT);
            memcpy(g_pager.state[pick_of[i]], e, LOADOUT_SLOT);
            g_pager.shown[pick_of[i]] = 1;
        }
        g_pager.active = 1;
        LOG_ONCE(LOG_PAGE, "record %p: %u picks and %u the game added: %u in all, one page", (void*)record, picks, added,
                 after);
        return;
    }
    char added_list[LOADOUT_MAX * 12] = "";
    for (uint32_t i = 0; i < after; i++)
        if (pick_of[i] < 0 && lstrlenA(added_list) + 12 < (int)sizeof added_list)
        {
            char one[12];
            wsprintfA(one, added_list[0] ? " %u" : "%u", EntryType(record, i));
            lstrcatA(added_list, one);
        }

    /* With this many entries of the game's, those the player can't use yet don't go to the mission in the list: they
     * are parked (see "parking"), unless that still leaves no room for a page. */
    uint8_t park[LOADOUT_MAX] = { 0 };
    uint32_t parks = 0;
    char parked_list[GAME_LIST_MAX * 12] = "";
    if (g_park_ok && matched == picks && added >= PARK_FROM)
        for (uint32_t i = 0; i < after && parks < GAME_LIST_MAX; i++)
        {
            uint32_t type = EntryType(record, i), j = 0;
            if (pick_of[i] >= 0 || !Parkable(type)) continue;
            while (j < i && !(park[j] && EntryType(record, j) == type)) j++;
            if (j < i) continue; /* a second entry of a type stays */
            park[i] = 1;
            parks++;
            char one[12];
            wsprintfA(one, parked_list[0] ? " %u" : "%u", type);
            lstrcatA(parked_list, one);
        }
    if (g_park_ok && matched == picks && added >= PARK_FROM)
    {
        /* what the choice was made from: each of the game's entries with its info row's loadout flags (+128) and the
         * kind of area it is tied to (+124, which RVA_AVAILABLE looks the player up in) */
        char info_list[LOADOUT_MAX * 28] = "";
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* info = pick_of[i] < 0 ? Info(EntryType(record, i)) : NULL;
            if (info == NULL || lstrlenA(info_list) + 28 >= (int)sizeof info_list) continue;
            char one[28];
            wsprintfA(one, " %u:%X:%u%s", EntryType(record, i), Get32(info + INFO_FLAGS), Get32(info + 124u),
                      park[i] ? "p" : "");
            lstrcatA(info_list, one);
        }
        LOG_ONCE(LOG_PARK, "parking: the game's entries, type:flags:area (p: can be parked):%s", info_list);
    }
    if (parks != 0 && added - parks + LIST_SPARE + MIN_PAGE > GAME_LIST_MAX)
    {
        memset(park, 0, sizeof park);
        parks = 0;
    }
    uint32_t stay = added - parks;

    uint8_t out[GAME_LIST_MAX][LOADOUT_SLOT];
    uint32_t count = 0;
    if (matched == picks && stay + LIST_SPARE + MIN_PAGE <= GAME_LIST_MAX)
    {
        memset(&g_pager, 0, sizeof g_pager);
        g_pager.picks = g_pager.items = picks;
        g_pager.per_page = GAME_LIST_MAX - LIST_SPARE - stay;
        g_pager.in_record = picks < g_pager.per_page ? picks : g_pager.per_page;
        g_pager.pages = (picks + g_pager.per_page - 1) / g_pager.per_page;
        g_pager.paged = 1;
        for (uint32_t i = 0; i < after; i++)
        {
            const uint8_t* e = record + LOADOUT_SLOTS + i * LOADOUT_SLOT;
            if (park[i])
            {
                memcpy(g_pager.park_fresh[g_pager.parks], e, LOADOUT_SLOT);
                memcpy(g_pager.park_state[g_pager.parks++], e, LOADOUT_SLOT);
                continue;
            }
            if (pick_of[i] < 0 && g_pager.fixed < GAME_LIST_MAX) g_pager.fixed_types[g_pager.fixed++] = Get32(e);
            if (pick_of[i] >= 0)
            {
                memcpy(g_pager.fresh[pick_of[i]], e, LOADOUT_SLOT);
                memcpy(g_pager.state[pick_of[i]], e, LOADOUT_SLOT);
                if ((uint32_t)pick_of[i] >= g_pager.per_page) continue;
                g_pager.shown[pick_of[i]] = 1;
            }
            memcpy(out[count++], e, LOADOUT_SLOT);
        }
        g_pager.active = 1;
        LOG_ONCE(LOG_PAGE, "record %p: %u picks and %u the game added (types %s): %u pages of %u picks (local player "
                 "id %llu)", (void*)record, picks, added, added_list, g_pager.pages, g_pager.per_page,
                 (unsigned long long)LocalPeer());
        if (parks != 0)
            LOG_ONCE(LOG_PARK, "parking: %u of the game's %u entries are out of the list until they can be used (types "
                     "%s); %u stay", parks, added, parked_list, stay);
    }
    else
    {
        /* drop the last picks (past the game's four) until it fits, then the end */
        uint32_t over = after - GAME_LIST_MAX, dropped = 0;
        for (uint32_t i = after; i-- > 0 && dropped < over;)
            if (pick_of[i] >= (int)GAME_SLOTS) { pick_of[i] = -2; dropped++; }
        for (uint32_t i = 0; i < after && count < GAME_LIST_MAX; i++)
            if (pick_of[i] != -2) memcpy(out[count++], record + LOADOUT_SLOTS + i * LOADOUT_SLOT, LOADOUT_SLOT);
        LOG_ONCE(LOG_GUARD, "record %p: %u picks (%u found again) and %u the game added (types %s): no room for pages; "
                 "left out: %u extra pick(s), %u kept", (void*)record, picks, matched, added, added_list, dropped, count);
    }
    memcpy(record + LOADOUT_SLOTS, out, (size_t)count * LOADOUT_SLOT);
    memset(record + LOADOUT_SLOTS + count * LOADOUT_SLOT, 0, (size_t)(after - count) * LOADOUT_SLOT);
    Put32(record + LOADOUT_COUNT, count);
}

/* A reset of the local player's list (its count drops; the game fills it again from the record after) starts the
 * pages over too: fresh uses and cooldowns, page 1, which is what the record holds. */
static uint64_t Reset(uint64_t unused, uint32_t peer, uint8_t preset, uint32_t group)
{
    const uint8_t* list = g_pager.active ? LocalList() : NULL;
    uint32_t before = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    uint64_t result = g_reset(unused, peer, preset, group);
    if (list != NULL && Get32(list + LOADOUT_COUNT) < before)
    {
        memcpy(g_pager.state, g_pager.fresh, sizeof g_pager.state);
        memset(g_pager.gone, 0, sizeof g_pager.gone);
        g_pager.page = 0;
        /* the entries taken in are not in the record: they go, and whoever added them adds them again or not */
        g_pager.items = g_pager.picks;
        if (g_pager.in_record != 0)
        {
            g_pager.per_page = g_pager.in_record;
            g_pager.pages = (g_pager.picks + g_pager.per_page - 1) / g_pager.per_page;
        }
        for (uint32_t k = 0; k < MAX_ITEMS; k++) g_pager.shown[k] = k < g_pager.in_record;
        memset(g_pager.held, 0, sizeof g_pager.held);
        memset(g_pager.held_until, 0, sizeof g_pager.held_until);
        memset(g_pager.rearm, 0, sizeof g_pager.rearm);
        /* the parked entries are not in the record either: all out again, as at ready-up */
        memcpy(g_pager.park_state, g_pager.park_fresh, sizeof g_pager.park_state);
        memset(g_pager.park_in, 0, sizeof g_pager.park_in);
        memset(g_pager.park_gone, 0, sizeof g_pager.park_gone);
        memset(g_pager.park_rearm, 0, sizeof g_pager.park_rearm);
        for (uint32_t c = 0; c < GAME_LIST_MAX; c++) g_pager.park_want[c] = 0;
        LOG_ONCE(LOG_PAGE, "pages: the local list was reset (%u before); back to page 1", before);
    }
    return result;
}

/* After a mission the lobby takes each player's loadout back from their in-mission list: the local one gets all its
 * picks again (not the page shown plus the game's own), so the loadout screen and the profile keep every slot. */
static uint8_t* CopyLoadout(uint64_t unused, uint8_t* out, uint64_t peer)
{
    uint8_t* result = g_copy_loadout(unused, out, peer);
    if (!g_pager.active || !g_pager.paged || out == NULL || out[0] == 0 || peer != LocalPeer()) return result;
    uint8_t* record = out + 8;
    uint32_t n = Get32(record + LOADOUT_COUNT);
    if (n > LOADOUT_MAX) return result;
    for (uint32_t k = 0; k < g_pager.picks; k++)
        memcpy(record + LOADOUT_SLOTS + k * LOADOUT_SLOT, g_pager.fresh[k], LOADOUT_SLOT);
    if (n > g_pager.picks)
        memset(record + LOADOUT_SLOTS + g_pager.picks * LOADOUT_SLOT, 0, (size_t)(n - g_pager.picks) * LOADOUT_SLOT);
    Put32(record + LOADOUT_COUNT, g_pager.picks);
    /* the game copies it often during a mission too (lookups by type: every pick is there, with its fresh uses) */
    LOG_ONCE(LOG_COPY, "loadout copied from the mission: %u entries there, the %u picks put in its place", n,
             g_pager.picks);
    return result;
}

/* The mission's packages are requested for the list's types when it loads: with every page in the list for that
 * moment, all of them load (and the copy the release walks later holds them all). */
static void LoadAssets(uint8_t* entry, uint32_t stage, uint8_t ack, uint64_t by, uint32_t extra)
{
    uint8_t* list = entry != NULL ? entry + HISTORY_LIST : NULL;
    if (list == NULL || !g_pager.active || Get64(entry) != LocalPeer())
    {
        g_load_assets(entry, stage, ack, by, extra);
        return;
    }
    uint32_t n = Get32(list + LOADOUT_COUNT), count = n;
    if (n > GAME_LIST_MAX)
    {
        g_load_assets(entry, stage, ack, by, extra);
        return;
    }
    for (uint32_t k = 0; k < g_pager.items && count < HISTORY_MAX; k++)
    {
        if (g_pager.gone[k] || g_pager.shown[k]) continue;
        memcpy(list + LOADOUT_SLOTS + count++ * LOADOUT_SLOT, g_pager.state[k], LOADOUT_SLOT);
    }
    for (uint32_t c = 0; c < g_pager.parks && count < HISTORY_MAX; c++) /* and the parked entries */
    {
        if (g_pager.park_gone[c] || g_pager.park_in[c]) continue;
        memcpy(list + LOADOUT_SLOTS + count++ * LOADOUT_SLOT, g_pager.park_state[c], LOADOUT_SLOT);
    }
    Put32(list + LOADOUT_COUNT, count);
    g_load_assets(entry, stage, ack, by, extra);
    memset(list + LOADOUT_SLOTS + n * LOADOUT_SLOT, 0, (size_t)(count - n) * LOADOUT_SLOT);
    Put32(list + LOADOUT_COUNT, n);
    LOG_ONCE(LOG_PAGE, "player history load (stage %u): %u in the list, %u from the other pages with it", stage, n,
             count - n);
}

/* Puts item k in the list as a held entry, the page as it is: 1 when it is there after. */
static int Bring(uint32_t k, const char* why)
{
    if (!Following()) return 0;
    g_bring = (int)k;
    int changed = SwitchPage(g_pager.page, why, 1);
    g_bring = -1;
    return changed > 0 && g_pager.shown[k];
}

/* A thrown stratagem names its slot in the list as it was when its code went in. After a page change that slot may
 * hold another: point it at its type's entry, first putting that entry in the list if it is out (or, when no row is
 * free or the pages are locked, changing to the page that holds it). */
static uint64_t CallActivate(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    int was = g_activating_local;
    g_activating_local = peer == LocalPeer();
    uint64_t result = g_activate(unused, peer, armed, where, flag);
    g_activating_local = was;
    return result;
}

static uint64_t Activate(uint64_t unused, uint64_t peer, uint32_t* armed, void* where, uint8_t flag)
{
    uint8_t* list = g_pager.active && armed != NULL && peer == LocalPeer() ? LocalList() : NULL;
    if (list == NULL) return CallActivate(unused, peer, armed, where, flag);
    uint32_t type = armed[0], slot = armed[1], n = Get32(list + LOADOUT_COUNT);
    const uint8_t* record;
    int in_hand = ArmedRow(&record);
    LOG_ONCE(LOG_HAND, "activation: type %u, slot %u (now type %u there), page %u, in-hand record's row %d", type,
             slot + 1, slot < n && slot < GAME_LIST_MAX ? EntryType(list, slot) : 0, g_pager.page + 1, in_hand + 1);
    if (n > GAME_LIST_MAX || (slot < n && EntryType(list, slot) == type)) return CallActivate(unused, peer, armed, where, flag);

    uint32_t i = 0;
    while (i < n && EntryType(list, i) != type) i++;
    if (i == n) FitPages(list);
    if (i == n)
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (!g_pager.gone[k] && Get32(g_pager.state[k]) == type && !g_pager.shown[k])
            {
                if (Bring(k, "a stratagem landing") || SwitchPage(k / g_pager.per_page, "a stratagem in hand", 1) > 0)
                {
                    n = Get32(list + LOADOUT_COUNT);
                    for (i = 0; i < n && EntryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
        for (uint32_t c = 0; c < g_pager.parks; c++)
            if (!g_pager.park_gone[c] && Get32(g_pager.park_state[c]) == type)
            {
                /* in hand since before it was parked: back in the list for its use (ParkAsk parks it again after) */
                g_pager.park_want[c] = 1;
                if (SwitchPage(g_pager.page, "a parked stratagem in hand", 1) > 0)
                {
                    n = Get32(list + LOADOUT_COUNT);
                    for (i = 0; i < n && EntryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(LOG_HAND, "activation: type %u (slot %u) is in no page; left to the game", type, slot + 1);
        return CallActivate(unused, peer, armed, where, flag);
    }
    LOG_ONCE(LOG_HAND, "activation: type %u was slot %u, now %u", type, slot + 1, i + 1);
    armed[1] = i;
    uint64_t result = CallActivate(unused, peer, armed, where, flag);
    armed[1] = slot;
    return result;
}

/* The same for a thrown stratagem that ends without being activated: the game stamps the time on the entry in the
 * ball's slot and the HUD row shows it for 2 s. The local player's ball is told by the player's u32 id, known from the
 * in-hand record's twin once a stratagem has been in hand (any ball that ends was). */
static void BallEnded(uint64_t unused, uint32_t player, uint32_t* ball)
{
    uint8_t* list = g_pager.active && ball != NULL && g_local_player != 0 && player == g_local_player ? LocalList() : NULL;
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    if (list == NULL || n > GAME_LIST_MAX)
    {
        g_ball_ended(unused, player, ball);
        return;
    }
    uint32_t type = ball[0], slot = ball[1], i = 0;
    LOG_ONCE(LOG_HAND, "a thrown stratagem ended without an activation: type %u, slot %u (now type %u there), page %u",
             type, slot + 1, slot < n ? EntryType(list, slot) : 0, g_pager.page + 1);
    if (slot < n && EntryType(list, slot) == type)
    {
        g_ball_ended(unused, player, ball);
        return;
    }
    while (i < n && EntryType(list, i) != type) i++;
    if (i == n)
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (!g_pager.gone[k] && Get32(g_pager.state[k]) == type && !g_pager.shown[k])
            {
                if (Bring(k, "a thrown stratagem that ended"))
                {
                    n = Get32(list + LOADOUT_COUNT);
                    for (i = 0; i < n && EntryType(list, i) != type; i++) {}
                }
                break;
            }
    if (i >= n)
    {
        LOG_ONCE(LOG_HAND, "a thrown stratagem ended: type %u (slot %u) is not in the list; left to the game", type, slot + 1);
        g_ball_ended(unused, player, ball);
        return;
    }
    LOG_ONCE(LOG_HAND, "a thrown stratagem ended: type %u was slot %u, now %u", type, slot + 1, i + 1);
    ball[1] = i;
    g_ball_ended(unused, player, ball);
    ball[1] = slot;
}

static void ListOpen(uint8_t* hud, uint8_t open)
{
    g_list_open(hud, open);
    g_list_is_open = hud != NULL && hud[HUD_LIST_OPEN] != 0;
}

/* ---- uses that rearm --------------------------------------------------------------------------------------------- */

/* HellForge 0.5's "rearms after uses" (a stats option, its docs/modding/stats-mods.md): a ticked stratagem's uses go
 * with no cooldown between them, the cooldown starts once they are spent, and when it ends they come back. HellForge
 * hooks the cooldown start too (this mod's detour runs first and calls its): spent, it notes the list row, and its
 * update refills that row after the cooldown, but only while the row holds the same type; a row seen with another
 * type is forgotten. A page change puts other entries in the rows, so a stratagem spent on one page would stay at 0
 * uses. The same is done here by entry instead of by row: an entry of this mod's (a pick, or a parked entry) that is
 * spent when its cooldown starts is marked, and the update gives it its uses at ready-up back once the cooldown has
 * ended, in the list on whatever row or out of it. A row that kept its entry is refilled by HellForge (its update
 * runs before the mods'), and the mark just goes. The game's own entries that stay on every page are not kept here:
 * their refill is HellForge's alone.
 * Only RVA_COOLDOWN marks: every use starts its cooldown there (research/page-change-findings.md) and it is the one
 * HellForge hooks; RVA_COOLDOWN_SYSTEMS sets a cooldown without a use.
 * The tick is HellForge's StratagemRearm table (SDK 20's hellforge_components.h: a u32 by stratagem type, 1 ticked),
 * read with get_live when the cooldown starts, since it can change while the game runs. An older HellForge has no
 * such table and is not asked, and a type HellForge refuses the tick on (Eagles, Eagle Rearm, team cooldowns, mods'
 * stratagems) has no row: not ticked, and nothing here runs. */
#define REARM_SDK 20u            /* the first SDK whose loader has the table (an older one logs every read of it) */
static int RearmsAfterUses(uint32_t type)
{
    /* HF_FIELD(StratagemRearm, rearms) spelled out: SDK 16's hellforge_components.h has no HfStratagemRearm */
    static const HfField rearms = { "StratagemRearm", 25480438u, 0, 4, HF_TYPE_U32, __LINE__ };
    HfLiveValue live;
    if (hf->version < REARM_SDK) return 0;
    return hf->get_live(self, type, &rearms, &live) != 0 && (uint32_t)live.now.number == 1u;
}

/* Where this mod's entries in the list are now, as a page change finds them (by type, in order): each item's row and
 * each parked entry's, or -1. */
static void FindEntries(const uint8_t* list, uint32_t n, int* found, int* park_row)
{
    uint8_t taken[GAME_LIST_MAX] = { 0 };
    for (uint32_t k = 0; k < MAX_ITEMS; k++) found[k] = -1;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || EntryType(list, i) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        found[k] = (int)i;
    }
    FindParks(list, n, taken, park_row);
}

/* After the game started a cooldown on the local list's entry `slot`: spent and ticked, it is marked. */
static void RearmMark(uint32_t slot)
{
    const uint8_t* list = LocalList();
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    if (list == NULL || n > GAME_LIST_MAX || slot >= n) return;
    const uint8_t* e = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
    uint32_t type = Get32(e);
    if (Get32(e + ENTRY_USES) != 0 || !RearmsAfterUses(type)) return;
    int found[MAX_ITEMS], park_row[GAME_LIST_MAX];
    FindEntries(list, n, found, park_row);
    uint8_t* mark = NULL;
    const uint8_t* fresh = NULL;
    for (uint32_t k = 0; k < g_pager.items; k++)
        if (found[k] == (int)slot) { mark = &g_pager.rearm[k]; fresh = g_pager.fresh[k]; }
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (park_row[c] == (int)slot) { mark = &g_pager.park_rearm[c]; fresh = g_pager.park_fresh[c]; }
    if (mark == NULL)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u in row %u is spent and rearms after uses, but its entry is the game's own "
                 "(not a pick or a parked entry): its refill is left to HellForge", type, slot + 1);
        return;
    }
    uint32_t full = Get32(fresh + ENTRY_USES);
    if (*mark || full == 0) return; /* marked by an earlier call for the same use, or nothing to give back */
    *mark = 1;
    LOG_ONCE(LOG_REARM, "rearm: type %u in row %u (page %u shown) is spent and rearms after uses: marked, its %u uses "
             "come back when its cooldown ends, in %d ms, wherever it is then", type, slot + 1, g_pager.page + 1, full,
             (int)(((int64_t)Get64(e + ENTRY_COOLDOWN_END) - (int64_t)Now()) / 1000));
}

/* One marked entry at `now` (NULL: used up, it left the list), with its row (or -1) and its page (0: a parked entry)
 * for the log: 1 once done with, 0 while its cooldown runs. */
static int RearmDone(uint8_t* entry, const uint8_t* fresh, int row, uint32_t page, uint64_t now)
{
    uint32_t type = Get32(fresh), full = Get32(fresh + ENTRY_USES);
    if (entry == NULL)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u was used up and left the list before its cooldown ended: not refilled",
                 type);
        return 1;
    }
    uint32_t left = Get32(entry + ENTRY_USES);
    if (left == 0 && now < Get64(entry + ENTRY_COOLDOWN_END)) return 0;
    char where[48];
    if (row >= 0) wsprintfA(where, page != 0 ? "in row %d" : "a parked entry in row %d", row + 1);
    else if (page != 0) wsprintfA(where, "out of the list, on page %u", page);
    else lstrcpyA(where, "parked, out of the list");
    if (left != 0)
    {
        LOG_ONCE(LOG_REARM, "rearm: type %u (%s) has %u uses again, not from this mod (HellForge refills a row that "
                 "kept its entry)", type, where, left);
        return 1;
    }
    Put32(entry + ENTRY_USES, full);
    LOG_ONCE(LOG_REARM, "rearm: type %u (%s) refilled now that its cooldown has ended: %u uses", type, where, full);
    return 1;
}

/* Every update: the marked entries whose cooldown has ended get their uses at ready-up back, wherever they are. */
static void RearmTick(void)
{
    if (memchr(g_pager.rearm, 1, sizeof g_pager.rearm) == NULL &&
        memchr(g_pager.park_rearm, 1, sizeof g_pager.park_rearm) == NULL) return;
    uint8_t* list = LocalList();
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    uint64_t now = Now();
    if (list == NULL || n > GAME_LIST_MAX || now == 0) return;
    int found[MAX_ITEMS], park_row[GAME_LIST_MAX];
    FindEntries(list, n, found, park_row);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.rearm[k]) continue;
        uint8_t* entry = found[k] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)found[k] * LOADOUT_SLOT : g_pager.state[k];
        /* used up, as a page change tells it (in a full list its row was written over: its state here is its entry) */
        if (g_pager.gone[k] || (g_pager.shown[k] && found[k] < 0 && n < GAME_LIST_MAX)) entry = NULL;
        if (RearmDone(entry, g_pager.fresh[k], found[k], g_pager.per_page != 0 ? k / g_pager.per_page + 1 : 1, now))
            g_pager.rearm[k] = 0;
    }
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        if (!g_pager.park_rearm[c]) continue;
        uint8_t* entry = park_row[c] >= 0 ? list + LOADOUT_SLOTS + (uint32_t)park_row[c] * LOADOUT_SLOT :
                         g_pager.park_state[c];
        if (g_pager.park_gone[c] || ParkUsedUp(c, park_row, n)) entry = NULL;
        if (RearmDone(entry, g_pager.park_fresh[c], park_row[c], 0, now)) g_pager.park_rearm[c] = 0;
    }
}

/* ---- Eagles ------------------------------------------------------------------------------------------------------ */

/* The game keeps its Eagles together only within the list: a cooldown starting on one Eagle (or on Eagle Rearm) is
 * given to the other Eagles there, and the rearm refills their uses. Eagles on another page get the same here, and
 * they count when the game asks whether any Eagle still has uses left (it starts the rearm by itself when none has) or
 * whether any is below its full uses. */

static int IsEagle(uint32_t type)
{
    const uint8_t* info = Info(type);
    return info != NULL && Get32(info + INFO_LINKED) == TYPE_EAGLE_REARM;
}

static int OnPage(uint32_t k) { return k < MAX_ITEMS && g_pager.shown[k]; }

/* After the game started a cooldown on the local list's entry `slot`. */
static void MirrorEagles(uint32_t slot)
{
    const uint8_t* list = g_eagles_ok ? LocalList() : NULL;
    if (list == NULL || slot >= Get32(list + LOADOUT_COUNT) || slot >= GAME_LIST_MAX) return;
    const uint8_t* from = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
    uint32_t type = Get32(from);
    int rearm = type == TYPE_EAGLE_REARM;
    if (!rearm && !IsEagle(type)) return;
    uint64_t now = Now(), end = Get64(from + ENTRY_COOLDOWN_END);
    uint32_t followed = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        uint32_t t = Get32(g_pager.state[k]);
        if (g_pager.gone[k] || OnPage(k) || t == type || !IsEagle(t)) continue;
        Put64(g_pager.state[k] + ENTRY_COOLDOWN_END, end);
        Put64(g_pager.state[k] + ENTRY_START, now);
        if (rearm) Put32(g_pager.state[k] + ENTRY_USES, Get32(g_pager.fresh[k] + ENTRY_USES));
        followed++;
    }
    if (followed == 0) return;
    LOG_ONCE(LOG_EAGLE, "%s (type %u, row %u): %u Eagle(s) on other pages follow, cooldown ends in %d ms",
             rearm ? "Eagle Rearm" : "Eagle", type, slot + 1, followed, (int)(((int64_t)end - (int64_t)now) / 1000));
    if (!rearm) return;
    /* the game refills the list's Eagles with uses it computes; the other pages' get their uses at ready-up */
    uint32_t n = Get32(list + LOADOUT_COUNT);
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t t = EntryType(list, i);
        if (!IsEagle(t)) continue;
        for (uint32_t k = 0; k < g_pager.items; k++)
            if (Get32(g_pager.fresh[k]) == t)
                LOG_ONCE(LOG_EAGLE, "Eagle Rearm: type %u in the list has %u uses, %u at ready-up", t,
                         Get32(list + LOADOUT_SLOTS + i * LOADOUT_SLOT + ENTRY_USES),
                         Get32(g_pager.fresh[k] + ENTRY_USES));
    }
}

static void Cooldown(uint8_t* history, uint64_t peer, uint32_t slot, uint8_t set_start, float seconds)
{
    g_cooldown(history, peer, slot, set_start, seconds);
    if (!g_eagles_ok || !g_pager.active || peer != LocalPeer()) return;
    const uint8_t* list = LocalList();
    if (list != NULL && slot < Get32(list + LOADOUT_COUNT) && slot < GAME_LIST_MAX)
    {
        const uint8_t* e = list + LOADOUT_SLOTS + slot * LOADOUT_SLOT;
        LOG_ONCE(LOG_HAND, "used: type %u in row %u (page %u), its call-in ends in %d ms", Get32(e), slot + 1,
                 g_pager.page + 1, (int)(((int64_t)Get64(e + ENTRY_CALL_END) - (int64_t)Now()) / 1000));
    }
    MirrorEagles(slot);
    RearmMark(slot);
}

static void CooldownSystems(uint64_t peer, uint32_t slot, uint8_t set_start, float seconds)
{
    g_cooldown_systems(peer, slot, set_start, seconds);
    if (g_pager.active && peer == LocalPeer()) MirrorEagles(slot);
}

/* An Eagle on another page with uses left. */
static int EagleLeft(int below_full)
{
    for (uint32_t k = 0; k < g_pager.items && g_eagles_ok; k++)
    {
        if (g_pager.gone[k] || OnPage(k) || !IsEagle(Get32(g_pager.state[k]))) continue;
        uint32_t uses = Get32(g_pager.state[k] + ENTRY_USES);
        if (below_full ? uses < Get32(g_pager.fresh[k] + ENTRY_USES) : uses != 0) return 1;
    }
    return 0;
}

/* Asked by the local player's activation (its call that starts the rearm by itself), or by effects. Only the first is
 * answered for the pages: the player's u32 id is not mapped here (the game's own mapping reads out of bounds for an id
 * it doesn't know). */
static uint8_t EaglesSpent(uint8_t* unused, uint32_t player)
{
    uint8_t spent = g_eagles_spent(unused, player);
    if (spent && g_pager.active && g_activating_local && EagleLeft(0))
    {
        LOG_ONCE(LOG_EAGLE, "the list's Eagles are spent, but not those on other pages: no rearm by itself yet");
        return 0;
    }
    return spent;
}

static uint8_t EaglesUsed(uint8_t* unused, uint8_t* list)
{
    uint8_t used = g_eagles_used(unused, list);
    if (used || !g_pager.active || list == NULL || list != LocalList() || !EagleLeft(1)) return used;
    /* an Eagle on another page is below its full uses: Eagle Rearm shows (it is asked for that) on every page, or
     * with page_rearm = off only on the pages that hold an Eagle, as in a list of the game's own */
    if (g_page_rearm) return 1;
    uint32_t n = Get32(list + LOADOUT_COUNT);
    for (uint32_t i = 0; i < n && i < GAME_LIST_MAX; i++)
        if (IsEagle(EntryType(list, i))) return 1;
    return 0;
}

/* ---- the page label ---------------------------------------------------------------------------------------------- */

/* "page/pages" at the top right of the in-mission list, while it is open and the picks are in pages. A text node of
 * the game's own kind, made the way a row makes its name (same font, colour, alpha and layer) and given its text the
 * way the row update gives a name, as a child of the list's first row: anchored and pivoted at the top right, so it
 * sits on the row's top right corner, LABEL_Y above it. All of it happens in the list's own update, on its thread.
 * The UI's y grows upwards. */
#define LABEL_X 0.0f
#define LABEL_Y 26.0f
#define LABEL_ALPHA 0.7f          /* the row names' (0x1835FEB) */
#define LABEL_LISTS 8u

typedef struct { uint8_t* list; uint8_t* node; int logged; } Label;
static Label g_labels[LABEL_LISTS];
static uint32_t g_label_next;
static int g_label_ok;            /* the label's code matched and its hook is in */

static int Linked(const uint8_t* parent, const uint8_t* node)
{
    const uint8_t* child = *(uint8_t* const*)(parent + NODE_FIRST_CHILD);
    for (uint32_t steps = 0; child != NULL && steps < 256; steps++, child = *(uint8_t* const*)(child + NODE_NEXT))
        if (child == node) return 1;
    return 0;
}

static Label* FindLabel(const uint8_t* list)
{
    for (uint32_t i = 0; i < LABEL_LISTS; i++)
        if (g_labels[i].list == list) return &g_labels[i];
    return NULL;
}

/* The label of this list, made (again) when it is not in the first row's children: the first time, and after the list
 * is built again (a row's init empties its children). A list at a new address gets a new node, and an old node is
 * never freed or reused for another list: an old list still alive may still have it in its children. */
static uint8_t* LabelOf(uint8_t* list)
{
    uint8_t* row0 = list + HUD_ROW0;
    if (*(uint8_t* const*)(row0 + NODE_CONTEXT) == NULL) return NULL;
    Label* l = FindLabel(list);
    if (l == NULL)
    {
        uint8_t* node = (uint8_t*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, TEXT_NODE_SIZE);
        if (node == NULL) return NULL;
        l = &g_labels[g_label_next++ % LABEL_LISTS];
        l->list = list;
        l->node = node;
        l->logged = 0;
    }
    uint8_t* node = l->node;
    if (*(uint8_t* const*)(node + NODE_PARENT) == row0 && Linked(row0, node)) return node;

    static const float kColor[3] = { 1.0f, 0.984f, 0.847f }; /* the row names' (0x21E2D20, y z w) */
    memset(node, 0, TEXT_NODE_SIZE);
    text_init(node);
    memcpy(node + NODE_CONTEXT, row0 + NODE_CONTEXT, 8); /* the font comes from the context: the list's */
    text_font(node, TEXT_STYLE_ROW, 1, 1, 1.0f, 0);
    node_set_position(node, Vec2(LABEL_X, LABEL_Y));
    node_set_pivot(node, Vec2(1.0f, 1.0f));
    node_set_anchor(node, Vec2(1.0f, 1.0f));
    node_set_alpha(node, LABEL_ALPHA);
    node_set_color(node, kColor);
    node_set_layer(node, LAYER_ROW_TEXT);
    node_set_visible(node, 0);
    node_add_child(row0, node, 0);
    l->logged = 0;
    LOG_ONCE(LOG_LABEL, "page label made: list %p, first row %p, node %p, context %p", (void*)list, (void*)row0,
             (void*)node, *(void* const*)(row0 + NODE_CONTEXT));
    return node;
}

static void LabelText(uint8_t* node, const char* text)
{
    char* now = (char*)node + TEXT_BUFFER;
    if (strcmp(now, text) == 0) return;
    lstrcpynA(now, text, TEXT_MAX);
    uint64_t cache = Get64(node + TEXT_CACHE);
    if (cache != 0)
    {
        text_release(0, cache);
        memset(node + TEXT_CACHE, 0, 8);
    }
    text_changed(node);
    node_layout(node);
}

/* For the test of a call-in across a page change: for some seconds after a change, each HUD row's entry index, type,
 * state (3: being called in or flashing after), flash time and call-in time left, logged when its type or state
 * changes. */
#define ROW_STRIDE 14176u
#define ROW_INDEX 14152u          /* u32: the list entry it shows */
#define ROW_TYPE 14156u
#define ROW_STATE 14168u
#define ROW_FLASH 14084u          /* float seconds */
#define ROW_CALL_LEFT 14104u      /* float seconds */
#define HUD_ROWS 16u

static void LogRows(const uint8_t* list)
{
    static uint32_t last[HUD_ROWS][2];
    static uint64_t window;
    uint64_t now = Now();
    if (now == 0 || now >= g_view_until) return;
    int first = window != g_view_until; /* the first frame after a change: every row of the list */
    window = g_view_until;
    const uint8_t* local = LocalList();
    uint32_t count = local != NULL ? Get32(local + LOADOUT_COUNT) : HUD_ROWS;
    if (first)
    {
        const uint8_t* record;
        int armed = ArmedRow(&record);
        LOG_ONCE(LOG_ROWS, "HUD after the change: in-hand record's row %d (type %u), list +227100 %d, +227104 %d", armed + 1,
                 record != NULL ? Get32(record + ARMED_TYPE) : 0, (int)Get32(list + 227100u), (int)Get32(list + 227104u));
    }
    for (uint32_t r = 0; r < HUD_ROWS && r < count; r++)
    {
        const uint8_t* row = list + HUD_ROW0 + r * ROW_STRIDE;
        uint32_t type = Get32(row + ROW_TYPE), state = Get32(row + ROW_STATE);
        float flash, left;
        memcpy(&flash, row + ROW_FLASH, 4);
        memcpy(&left, row + ROW_CALL_LEFT, 4);
        int changed = last[r][0] != type || last[r][1] != state;
        last[r][0] = type;
        last[r][1] = state;
        if (!first && !changed) continue;
        LOG_ONCE(LOG_ROWS, "HUD row %u: entry %u, type %u, state %u, flash %d ms, call-in left %d ms (page %u)", r + 1,
                 Get32(row + ROW_INDEX) + 1, type, state, (int)(flash * 1000.0f), (int)(left * 1000.0f),
                 g_pager.page + 1);
    }
}

/* Asks the game about each parked entry, the way it asks about the list's own for the HUD rows, and from the same
 * place (the HUD list's update): a copy of the local list that holds the parked entries instead. The game update
 * (Tick) then puts them in the list or takes them out. Only while the list's update has someone to show, as the game's
 * own rows are only then (it compares its third argument with a global first, 0x1834A1E: cmp r8d, [rip + ...]). */
static void ParkAsk(uint32_t shown)
{
    static ULONGLONG last;
    static uint8_t copy[LOADOUT_SIZE];
    uint32_t parks = g_pager.parks;
    if (!g_park_ok || !g_pager.active || parks == 0 || parks > GAME_LIST_MAX || !g_in_mission) return;
    const uint8_t* cmp = (const uint8_t*)(game + RVA_LIST_UPDATE + 14);
    int32_t disp;
    memcpy(&disp, cmp + 3, 4);
    if (shown == Get32(cmp + 7 + disp)) return;
    ULONGLONG ms = GetTickCount64();
    if (ms - last < PARK_EVERY_MS) return;
    last = ms;
    const uint8_t* list = LocalList();
    const uint8_t* stratagems = *(const uint8_t* const*)(game + RVA_G_STRATAGEMS);
    if (list == NULL || stratagems == NULL) return;
    memcpy(copy, list, LOADOUT_SIZE);
    memset(copy + LOADOUT_SLOTS, 0, GAME_LIST_MAX * LOADOUT_SLOT);
    for (uint32_t c = 0; c < parks; c++) memcpy(copy + LOADOUT_SLOTS + c * LOADOUT_SLOT, g_pager.park_state[c], 8);
    Put32(copy + LOADOUT_COUNT, parks);
    for (uint32_t c = 0; c < parks; c++)
        if (!g_pager.park_gone[c] && Get32(copy + LOADOUT_SLOTS + c * LOADOUT_SLOT) != 0)
            g_pager.park_want[c] = g_available(stratagems, copy, c) != 0;
}

/* What a HUD row keeps of the entry it showed before, after a change of the list:
 *   its flash (row + ROW_FLASH): "being called in" held for 1.5 s after the entry's call-in ended. While it is above 0,
 *     HudStratagemRow_Update keeps the row's state and only counts it down, whatever entry the row shows by then. A
 *     row that had no entry also starts one, for an entry called in at any time before (seen in game, 0.2.0);
 *   its linger (row + ROW_LINGER): the row stays shown with the list closed for 2 or 3 s after its state changed from
 *     "on cooldown" to "ready", or from "in hand" or "being called in" to another. An entry on cooldown replaced by
 *     one that is ready looks like that change: the new entry showed by itself, with its code, after the list closed.
 * The rows that show another entry lose both, before and after the list's update: every list that updates within
 * FLASH_LIVE_MS of the change (so not only the first one to come by, and for the updates the states settle in). */
#define ROW_LINGER 14080u         /* float seconds */
static void SettleRows(uint8_t* list)
{
    LONG rows = g_flash_rows;
    if (rows == 0 || list == NULL) return;
    if (GetTickCount64() > (ULONGLONG)g_flash_until)
    {
        InterlockedAnd(&g_flash_rows, ~rows);
        return;
    }
    for (uint32_t r = 0; r < HUD_ROWS; r++)
    {
        uint8_t* row = list + HUD_ROW0 + r * ROW_STRIDE;
        uint32_t entry = Get32(row + ROW_INDEX);
        float flash, linger;
        memcpy(&flash, row + ROW_FLASH, 4);
        memcpy(&linger, row + ROW_LINGER, 4);
        if (entry >= GAME_LIST_MAX || ((rows >> entry) & 1) == 0) continue;
        if (flash > 0.0f)
        {
            LOG_ONCE(LOG_HUD, "HUD row %u (entry %u, state %u): its flash of %d ms cleared after the change", r + 1,
                     entry + 1, Get32(row + ROW_STATE), (int)(flash * 1000.0f));
            memset(row + ROW_FLASH, 0, 4);
        }
        if (linger > 0.0f)
        {
            LOG_ONCE(LOG_HUD, "HUD row %u (entry %u, state %u): its linger of %d ms cleared after the change", r + 1,
                     entry + 1, Get32(row + ROW_STATE), (int)(linger * 1000.0f));
            memset(row + ROW_LINGER, 0, 4);
        }
    }
}

static void ListUpdate(uint8_t* list, float a, uint32_t b, float c)
{
    SettleRows(list);
    g_list_update(list, a, b, c);
    SettleRows(list);
    ParkAsk(b);
    if (list != NULL && list[HUD_LIST_OPEN] != 0) InterlockedExchange64(&g_list_seen, (LONG64)GetTickCount64());
    if (list != NULL && g_pager.active) LogRows(list);
    if (list == NULL || !g_label_ok) return;
    int show = g_pager.active && g_pager.pages >= 2 && list[HUD_LIST_OPEN] != 0;
    if (!show)
    {
        Label* l = FindLabel(list);
        if (l != NULL && Get64(l->node + NODE_PARENT) == (uint64_t)(uintptr_t)(list + HUD_ROW0))
            node_set_visible(l->node, 0);
        return;
    }
    uint8_t* node = LabelOf(list);
    if (node == NULL) return;
    char text[24];
    wsprintfA(text, "%u/%u", g_pager.page + 1, g_pager.pages);
    LabelText(node, text);
    node_set_visible(node, 1);
    Label* l = FindLabel(list);
    if (l != NULL && l->logged < 2)
    {
        /* the second frame too: the size comes from the layout */
        l->logged++;
        float size[2], row[2];
        memcpy(size, node + NODE_SIZE_X, 8);
        memcpy(row, list + HUD_ROW0 + NODE_SIZE_X, 8);
        LOG_ONCE(LOG_LABEL, "page label shows \"%s\": its size %d x %d, the first row's %d x %d", text, (int)size[0],
                 (int)size[1], (int)row[0], (int)row[1]);
    }
}

static int GameFocused(void)
{
    DWORD pid = 0;
    HWND window = GetForegroundWindow();
    if (window != NULL) GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

/* ---- the mouse wheel --------------------------------------------------------------------------------------------- */

/* GetAsyncKeyState has no wheel, and the mod has no way into the game's own input on its update, so a low-level mouse
 * hook on a thread of the mod's own sees the wheel. While the list is open with pages and the game has focus, each
 * notch (120) counts a step, up = next page (the previous with page_wheel_invert), and the wheel message goes no
 * further (best effort: a game reading raw input may still see it). The game update takes the steps. "Open" expires by itself (g_wheel_until, renewed by
 * every game update that sees the list open and, with the label's hook, drawn), so the wheel is never kept from
 * anything else if the game stops updating or the list goes away without closing. */
#define WHEEL_LIVE_MS 250u
static volatile LONG64 g_wheel_until; /* GetTickCount64 */
static volatile LONG g_wheel_steps;   /* + next, - previous */
static HHOOK g_mouse_hook;
static HANDLE g_wheel_thread;
static DWORD g_wheel_thread_id;

/* While the count control is being typed into (and its card updated in the last 250 ms, with the game in front): every
 * key goes to it and not to the game. A key let go whose press the hook took is taken too, so the game never sees half
 * a key. The Windows keys and Alt+Tab go through. */
static HHOOK g_keyboard_hook;
static LRESULT CALLBACK KeyboardHook(int code, WPARAM message, LPARAM data)
{
    static uint8_t taken[256];
    if (code == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)data;
        uint32_t vk = k->vkCode & 0xFFu;
        int down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        int typing = g_ctl_editing && GetTickCount64() - (ULONGLONG)g_ctl_edit_seen < 250u && GameFocused();
        int passes = vk == VK_LWIN || vk == VK_RWIN || (vk == VK_TAB && (k->flags & LLKHF_ALTDOWN) != 0);
        if (down && typing && !passes)
        {
            taken[vk] = 1;
            AcquireSRWLockExclusive(&g_typed_lock);
            if (g_typed_head - g_typed_tail < 16) g_typed_keys[g_typed_head++ % 16] = vk;
            ReleaseSRWLockExclusive(&g_typed_lock);
            return 1;
        }
        if (!down && taken[vk])
        {
            taken[vk] = 0;
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, message, data);
}

static LRESULT CALLBACK MouseHook(int code, WPARAM message, LPARAM data)
{
    static int rest; /* a high-resolution wheel's part of a notch */
    static int ctl_rest;
    if (code == HC_ACTION && message == WM_LBUTTONDOWN && g_ctl_editing) InterlockedExchange(&g_ctl_clicked, 1);
    if (code == HC_ACTION && message == WM_MOUSEWHEEL && GetTickCount64() < (ULONGLONG)g_ctl_wheel_until &&
        GameFocused())
    {
        /* over the loadout card's count control: up adds a slot */
        ctl_rest += (short)HIWORD(((const MSLLHOOKSTRUCT*)data)->mouseData);
        for (; ctl_rest >= WHEEL_DELTA; ctl_rest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_ctl_wheel_steps, 1);
        for (; ctl_rest <= -WHEEL_DELTA; ctl_rest += WHEEL_DELTA) InterlockedExchangeAdd(&g_ctl_wheel_steps, -1);
        return 1;
    }
    ctl_rest = 0;
    if (code == HC_ACTION && message == WM_MOUSEWHEEL)
    {
        if (GetTickCount64() >= (ULONGLONG)g_wheel_until || !GameFocused()) rest = 0;
        else
        {
            rest += (short)HIWORD(((const MSLLHOOKSTRUCT*)data)->mouseData);
            LONG up = g_wheel_invert ? -1 : 1;
            for (; rest >= WHEEL_DELTA; rest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_wheel_steps, up);
            for (; rest <= -WHEEL_DELTA; rest += WHEEL_DELTA) InterlockedExchangeAdd(&g_wheel_steps, -up);
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, message, data);
}

static DWORD WINAPI WheelThread(void* unused)
{
    (void)unused;
    HMODULE module = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)(void*)MouseHook, &module);
    MSG msg;
    PeekMessageW(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE); /* the thread's message queue, for WM_QUIT */
    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, module, 0);
    g_keyboard_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHook, module, 0);
    g_keyboard_ok = g_keyboard_hook != NULL;
    if (!g_keyboard_ok)
        LOG_ONCE(LOG_WHEEL, "no keyboard hook (error %lu): the loadout card's count can't be typed", GetLastError());
    if (g_mouse_hook == NULL)
    {
        LOG_ONCE(LOG_WHEEL, "mouse wheel: no mouse hook (error %lu); the page keys still work", GetLastError());
        return 0;
    }
    while (GetMessageW(&msg, NULL, 0, 0) > 0) DispatchMessageW(&msg);
    UnhookWindowsHookEx(g_mouse_hook);
    g_mouse_hook = NULL;
    if (g_keyboard_hook != NULL) UnhookWindowsHookEx(g_keyboard_hook);
    g_keyboard_hook = NULL;
    g_keyboard_ok = 0;
    return 0;
}

static void StartWheel(void)
{
    if ((!g_wheel_on && !g_loadout_hooked) || g_wheel_thread != NULL) return; /* (the count control takes it too) */
    g_wheel_thread = CreateThread(NULL, 0, WheelThread, NULL, 0, &g_wheel_thread_id);
    if (g_wheel_thread == NULL) hf->log(self, "mouse wheel: no thread (error %lu); the page keys still work", GetLastError());
}

static void StopWheel(void)
{
    InterlockedExchange64(&g_wheel_until, 0);
    if (g_wheel_thread == NULL) return;
    PostThreadMessageW(g_wheel_thread_id, WM_QUIT, 0, 0);
    CloseHandle(g_wheel_thread); /* not waited for: the DLL stays loaded, and the hook goes when the thread ends */
    g_wheel_thread = NULL;
}

/* ---- every game update ------------------------------------------------------------------------------------------- */

/* The stratagem in hand, every update: the in-hand record is kept on the row its entry is in, an entry in hand that is
 * out of the list is put in it, and a held entry that is done (not in hand any more, landed and called in) leaves the
 * list again, so the rows the page leaves free are free for the next. */
static void FollowHand(ULONGLONG ms)
{
    Hand hand;
    int in_hand = HandOf(&hand); /* (also learns the local player's id, for BallEnded) */
    if (g_hand_moved.pending)
    {
        /* the record this mod wrote an update ago: does the game keep the row? */
        g_hand_moved.pending = 0;
        if (!in_hand) LOG_ONCE(LOG_HAND, "in hand: an update after type %u's record was pointed at row %u, no record is "
                               "there", g_hand_moved.type, g_hand_moved.row + 1);
        else
            LOG_ONCE(LOG_HAND, "in hand: an update after type %u's record was pointed at row %u, it names type %u, row %u"
                     "; its twin row %d%s", g_hand_moved.type, g_hand_moved.row + 1, hand.type, hand.row + 1,
                     hand.twin != NULL ? (int)Get32(hand.twin + TWIN_ROW) + 1 : 0,
                     hand.type == g_hand_moved.type && hand.row == g_hand_moved.row ? " (kept)" : " (NOT kept)");
    }
    uint8_t* list = Following() ? LocalList() : NULL;
    uint32_t n = list != NULL ? Get32(list + LOADOUT_COUNT) : 0;
    if (list == NULL || n > GAME_LIST_MAX) return;

    /* The record names a row that holds another entry. Not acted on at once: when the stratagem list opens, the record
     * shows for one update with the type and row of the last stratagem thrown, before the game clears it or the next
     * code fills it (seen in game, 0.2.0: that stratagem was put in the list of the page shown, for nothing). */
    static uint32_t odd_type, odd_row;
    static ULONGLONG odd_since;
    int odd = in_hand && !(hand.row < n && EntryType(list, hand.row) == hand.type);
    if (!odd) odd_since = 0;
    else if (odd_since == 0 || odd_type != hand.type || odd_row != hand.row)
    {
        odd_type = hand.type;
        odd_row = hand.row;
        odd_since = ms;
    }
    if (odd && ms - odd_since >= HAND_SETTLE_MS)
    {
        /* still so (the list changed between the code and the hand, or in a way this mod did not make): its type's
         * entry, put in the list first if it is out */
        static ULONGLONG tried;      /* the list is not written again every update for an entry that finds no row */
        static uint32_t said_type, said_row;
        uint32_t i = 0;
        while (i < n && EntryType(list, i) != hand.type) i++;
        if (i == n && ms - tried >= 250)
            for (uint32_t k = 0; k < g_pager.items; k++)
                if (!g_pager.gone[k] && Get32(g_pager.state[k]) == hand.type && !g_pager.shown[k])
                {
                    tried = ms;
                    g_refitting = 1;
                    if (Bring(k, "a stratagem in hand"))
                    {
                        n = Get32(list + LOADOUT_COUNT);
                        for (i = 0; i < n && EntryType(list, i) != hand.type; i++) {}
                    }
                    g_refitting = 0;
                    break;
                }
        if (i < n) HandMove(hand.type, hand.row, i, n, "its row held another entry");
        else if (said_type != hand.type || said_row != hand.row)
        {
            said_type = hand.type;
            said_row = hand.row;
            LOG_ONCE(LOG_HAND, "in hand: type %u's record names row %u, which holds type %u, and the type is not in the "
                     "list", hand.type, hand.row + 1, hand.row < n ? EntryType(list, hand.row) : 0);
        }
    }

    uint64_t now = Now();
    int done = 0;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.held[k] || g_pager.gone[k]) continue;
        uint32_t type = Get32(g_pager.state[k]), i = 0;
        if (in_hand && hand.type == type)
        {
            g_pager.held_until[k] = ms + HELD_GRACE_MS;
            continue;
        }
        while (i < n && EntryType(list, i) != type) i++;
        if (i < n && CallingIn(list + LOADOUT_SLOTS + i * LOADOUT_SLOT, now)) continue;
        if (ms >= g_pager.held_until[k]) done = 1;
    }
    if (done)
    {
        g_refitting = 1;
        SwitchPage(g_pager.page, "a held stratagem is done", 0);
        g_refitting = 0;
    }
}

/* The list is still the mission's: one of the game's entries it went to the mission with (Reinforce, Resupply...) is
 * in it. When the mission ends the game puts the profile's loadout, picks only, in the same list, some seconds before
 * it resets it and while the game's state is still the mission's. Those picks are the pages' own types, so the update
 * took the list for a page too full and cut it down to one (seen in the logs up to 0.2.0's first build: 16 -> 14, and
 * 16 -> 13 with another page's entries). Nothing was seen to go wrong after, but the list is not this mod's then. */
static int MissionList(const uint8_t* list)
{
    uint32_t n = Get32(list + LOADOUT_COUNT);
    if (g_pager.fixed == 0) return 1;
    for (uint32_t i = 0; i < n && i < GAME_LIST_MAX; i++)
        for (uint32_t j = 0; j < g_pager.fixed; j++)
            if (EntryType(list, i) == g_pager.fixed_types[j]) return 1;
    return 0;
}

/* ---- exports ------------------------------------------------------------------------------------------------------ */

/* Functions other code mods call by name (more_stratagem_slots.h, where they are described). Their names and what they
 * do never change: a new version only adds functions. They run on the game thread, as this mod's own work does. */
static volatile LONG g_page_request = -1; /* mss_set_page: the page asked for, taken by Tick */
static int g_started;                     /* hellforge_mod_init succeeded: the exports answer */

/* The pages answer only as Tick works on them: during a mission, for the local player's picks (checked in the local
 * list), while the list is still the mission's */
static int PagesLive(void)
{
    if (!g_started || !g_pager.active || !g_pager.checked || !g_in_mission || g_pager.pages == 0) return 0;
    const uint8_t* list = LocalList();
    return list != NULL && MissionList(list);
}

extern "C" HF_MOD_EXPORT uint32_t mss_version(void) { return g_started ? MSS_VERSION : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_slots(void) { return g_started ? g_slots : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_get_slots(const void* card, uint32_t* types, uint32_t capacity)
{
    /* a card with no extra slots (built with slots = 4, or before the loadout hooks went in) is the game's: not read */
    if (!g_started || card == NULL || (types == NULL && capacity != 0)) return 0;
    uint8_t* panel = (uint8_t*)card + CARD_PANEL;
    Panel* p = FindPanel(panel);
    if (p == NULL || !p->built || p->extra == 0) return 0;
    for (uint32_t i = 0; i < PanelSlots(p) && i < capacity; i++)
    {
        const uint8_t* w = i < GAME_SLOTS ? GameSlot(panel, i) : Extra(p, i - GAME_SLOTS);
        types[i] = Locked(w) ? MSS_SLOT_LOCKED : Get32(w + WIDGET_TYPE);
    }
    return PanelSlots(p);
}

extern "C" HF_MOD_EXPORT uint32_t mss_page(void) { return PagesLive() ? g_pager.page : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_page_count(void) { return PagesLive() ? g_pager.pages : 0; }

extern "C" HF_MOD_EXPORT uint32_t mss_picks(MssPick* picks, uint32_t capacity)
{
    if (!PagesLive() || (picks == NULL && capacity != 0)) return 0;
    uint32_t items = g_pager.items < MAX_ITEMS ? g_pager.items : MAX_ITEMS;
    for (uint32_t k = 0; k < items && k < capacity; k++)
    {
        picks[k].type = Get32(g_pager.state[k]);
        picks[k].page = g_pager.per_page != 0 ? k / g_pager.per_page : 0;
        picks[k].flags = ((g_pager.shown[k] || g_pager.held[k]) && !g_pager.gone[k] ? MSS_PICK_SHOWN : 0) |
                         (g_pager.gone[k] ? MSS_PICK_USED_UP : 0) | (k >= g_pager.picks ? MSS_PICK_ADDED : 0);
    }
    return items;
}

extern "C" HF_MOD_EXPORT int mss_set_page(uint32_t page)
{
    if (!PagesLive() || page >= g_pager.pages) return 0;
    InterlockedExchange(&g_page_request, (LONG)page);
    return 1;
}

static int g_hook_tried; /* InstallHooks ran (once) */
static int g_hooked;     /* the main hooks are in: Tick does its work */
static void InstallHooks(HfMod* mod);
static void SettingsTick(void); /* see "settings in force" */


/* The page keys and the wheel, while the list is open. Until then, waits for the game to reach the ship, where the
 * hooks go in (see InstallHooks). */
static void Tick(HfMod* mod, float dt, void* user)
{
    (void)mod; (void)dt; (void)user;
    SettingsTick(); /* the menu's Apply and the host's settings, hooks or not */
    if (!g_hooked)
    {
        uint32_t state = hf->game_state(self);
        if (!g_hook_tried && state != HF_STATE_NONE && state != HF_STATE_SPLASH && state != HF_STATE_TITLE)
            InstallHooks(self);
        return;
    }
    static int was_prev, was_next;
    int prev = (GetAsyncKeyState((int)g_key_prev) & 0x8000) != 0, next = (GetAsyncKeyState((int)g_key_next) & 0x8000) != 0;
    int press_prev = prev && !was_prev, press_next = next && !was_next;
    was_prev = prev;
    was_next = next;
    ULONGLONG ms = GetTickCount64();
    /* What other mods (or the mission) added to the list since the last update: counted, taken into the pages, and if
     * the list is then fuller than a page allows, the page is put in again so the rows left free are free again (the
     * next addition needs them). With page_lock = on, held back like any page change while a stratagem is coming in. */
    int mission = hf->game_state(self) == HF_STATE_MISSION;
    InterlockedExchange(&g_in_mission, mission);
    /* a list that is not the mission's (any more, or yet) is left as it is: no refit, no page change */
    static int was_ours = 1;
    const uint8_t* ours_list = g_pager.active && mission ? LocalList() : NULL;
    int ours = ours_list != NULL && MissionList(ours_list);
    if (ours_list != NULL && ours != was_ours)
    {
        was_ours = ours;
        if (ours) LOG_ONCE(LOG_PAGE, "pages: the list is the mission's again");
        else
            LOG_ONCE(LOG_PAGE, "pages: none of the game's %u entries from ready-up are in the list (%u entries; the "
                     "mission is over?): the list is left as it is", g_pager.fixed, Get32(ours_list + LOADOUT_COUNT));
    }
    if (g_pager.active && mission && ours)
    {
        const uint8_t* now = LocalList();
        uint32_t n = now != NULL ? Get32(now + LOADOUT_COUNT) : 0;
        if (now != NULL && !g_pager.checked && n >= g_pager.in_record && n <= GAME_LIST_MAX)
        {
            /* the record the pages were set up from must be this player's: its picks are in this player's list */
            uint8_t taken[GAME_LIST_MAX] = { 0 };
            uint32_t seen = 0;
            for (uint32_t k = 0; k < g_pager.in_record; k++)
            {
                uint32_t type = Get32(g_pager.state[k]), i = 0;
                while (i < n && (taken[i] || EntryType(now, i) != type)) i++;
                if (i < n) { taken[i] = 1; seen++; }
            }
            g_pager.checked = 1;
            if (seen < g_pager.in_record)
            {
                LOG_ONCE(LOG_PAGE, "pages: only %u of the record's %u picks are in the local list (another player's "
                         "record?): no pages this mission", seen, g_pager.in_record);
                g_pager.active = 0;
            }
        }
        if (now != NULL && g_pager.active && g_pager.checked && g_eagles_ok) RearmTick();
        if (now != NULL && g_pager.active && g_pager.checked && g_follow_ok) FollowHand(ms);
        if (now != NULL && g_pager.active && g_pager.checked && FitPages(now) > g_pager.per_page)
        {
            g_refitting = 1;
            SwitchPage(g_pager.page, "room in the list", 0);
            g_refitting = 0;
        }
        /* A parked entry the game would show now goes in the list, one it would not goes out (see "parking"): the
         * same page again, around them. Held back like any change of rows, and asked again. */
        static ULONGLONG park_tried;
        if (now != NULL && g_pager.active && g_pager.checked && ParkPending() && ms - park_tried >= PARK_EVERY_MS)
        {
            park_tried = ms;
            g_refitting = g_park_refit = 1;
            SwitchPage(g_pager.page, "a parked stratagem", 0);
            g_refitting = g_park_refit = 0;
        }
        /* a page another mod asked for (mss_set_page): as a page key would, held back the same way */
        LONG asked = InterlockedExchange(&g_page_request, -1);
        if (asked >= 0 && now != NULL && g_pager.active && g_pager.checked && (uint32_t)asked < g_pager.pages &&
            (uint32_t)asked != g_pager.page && SwitchPage((uint32_t)asked, "another mod", 0) > 0)
            play_sound(0, SOUND_MOVE);
    }
    else
        InterlockedExchange(&g_page_request, -1); /* no pages now: an old request does not wait for the next mission */
    int live = g_pager.active && (!mission || ours) && g_pager.pages >= 2 && g_list_is_open &&
               (!g_label_ok || ms - (ULONGLONG)g_list_seen < WHEEL_LIVE_MS) && GameFocused();
    /* page_wheel off (after the thread started): the hook takes no wheel, and steps from before are dropped */
    InterlockedExchange64(&g_wheel_until, live && g_wheel_on ? (LONG64)(ms + WHEEL_LIVE_MS) : 0);
    LONG wheel = InterlockedExchange(&g_wheel_steps, 0);
    if (!g_wheel_on) wheel = 0;
    if (!live) return;
    int step = press_next ? 1 : press_prev ? -1 : wheel > 0 ? 1 : wheel < 0 ? -1 : 0; /* a step per update */
    if (step == 0) return;
    if (!press_next && !press_prev && (wheel > 1 || wheel < -1))
        InterlockedExchangeAdd(&g_wheel_steps, wheel - step); /* the rest for the next updates */
    const char* why = press_next ? "next key" : press_prev ? "previous key" :
                      (step > 0) != (g_wheel_invert != 0) ? "wheel up" : "wheel down";
    uint32_t to = step > 0 ? (g_pager.page + 1) % g_pager.pages : (g_pager.page + g_pager.pages - 1) % g_pager.pages;
    if (SwitchPage(to, why, 0) > 0) play_sound(0, SOUND_MOVE);
    else InterlockedExchange(&g_wheel_steps, 0); /* held back: drop the rest of the wheel's steps */
}

/* ---- settings ---------------------------------------------------------------------------------------------------- */

static uint32_t Clamp(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The player's own settings (g_own): from the settings file at the start, and from the settings menu after. The ones in
 * force are the globals above, set from these by ApplySettings, with slots and page_lock the host's while joined (see
 * "the host's settings").
 * The settings file is %LOCALAPPDATA%\hariyomari\more-stratagem-slots.ini. HellForge gives the game a
 * %LOCALAPPDATA% of its own, in its folder (userdata\environment\Local, or a copy of it in the session's folder with the
 * sandbox on, copied back when the game closes), which the game can write while it runs; the mods folder is held
 * read-only for the whole session. Until 0.4.0 the settings were in mods\more-stratagem-slots.ini: while that file is
 * there, its settings are copied into the new file at every start (it is the one a player edits by habit), and the new
 * file says so at its top. */
typedef struct
{
    uint32_t slots, collapse_rows, key_prev, key_next, menu_key; /* keys: Windows virtual-key codes */
    uint32_t menu_mods; /* MOD_...: held with menu_key */
    uint8_t collapse, collapse_animate, wheel, wheel_invert, page_lock, page_added, page_rearm;
    uint8_t unused; /* 0: no padding, so the menu compares two with memcmp */
} Settings;
#define KEYMOD_CTRL 1u
#define KEYMOD_SHIFT 2u
#define KEYMOD_ALT 4u
static const Settings kDefaults = { 8, 2, 'Q', 'E', VK_OEM_PLUS, KEYMOD_CTRL, 1, 1, 1, 0, 0, 1, 1, 0 };
static Settings g_own;   /* game thread */
static int g_old_file;   /* mods\more-stratagem-slots.ini was there at the start: its settings were copied */
#define SETTINGS_NAME "more-stratagem-slots.ini"
#define SETTINGS_FOLDER L"hariyomari"

static void ClampSettings(Settings* s)
{
    s->slots = Clamp(s->slots, GAME_SLOTS, MAX_SLOTS);
    s->collapse_rows = Clamp(s->collapse_rows, 2, MAX_SLOTS / PER_ROW);
    if (s->key_prev == 0 || s->key_prev > 254) s->key_prev = kDefaults.key_prev;
    if (s->key_next == 0 || s->key_next > 254) s->key_next = kDefaults.key_next;
    /* the menu's key: not Esc (it closes the menu), a mouse button nor a modifier on its own */
    uint32_t m = s->menu_key;
    if (m == 0 || m > 254 || m == VK_ESCAPE || m == VK_LBUTTON || m == VK_RBUTTON || m == VK_MBUTTON || m == VK_XBUTTON1 ||
        m == VK_XBUTTON2 || m == VK_SHIFT || m == VK_CONTROL || m == VK_MENU || (m >= VK_LSHIFT && m <= VK_RMENU) ||
        m == VK_LWIN || m == VK_RWIN)
    {
        s->menu_key = kDefaults.menu_key;
        s->menu_mods = kDefaults.menu_mods;
    }
    s->menu_mods &= KEYMOD_CTRL | KEYMOD_SHIFT | KEYMOD_ALT;
}

static int KeyEnd(char ch) { return ch == 0 || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '#'; }

/* A key as the file gives it: one letter or digit, F1 to F24, Plus or Minus (the main keyboard's, or the numpad's), or
 * a virtual-key code of two digits or more. 0: none. */
static uint32_t ParseKey(const char* v)
{
    if (_strnicmp(v, "plus", 4) == 0 && KeyEnd(v[4])) return VK_OEM_PLUS;
    if (_strnicmp(v, "minus", 5) == 0 && KeyEnd(v[5])) return VK_OEM_MINUS;
    int end1 = KeyEnd(v[1]);
    if (((*v >= 'A' && *v <= 'Z') || (*v >= 'a' && *v <= 'z') || (*v >= '0' && *v <= '9')) && end1)
        return (uint32_t)(*v >= 'a' && *v <= 'z' ? *v - 'a' + 'A' : *v);
    uint32_t code = 0;
    if ((*v == 'F' || *v == 'f') && v[1] >= '1' && v[1] <= '9')
    {
        for (v++; *v >= '0' && *v <= '9' && code < 100; v++) code = code * 10 + (uint32_t)(*v - '0');
        return code >= 1 && code <= 24 ? VK_F1 + code - 1 : 0;
    }
    for (; *v >= '0' && *v <= '9' && code < 256; v++) code = code * 10 + (uint32_t)(*v - '0');
    return code < 255 ? code : 0;
}

/* The menu's keys as the file gives them: Ctrl+, Shift+ and Alt+ (any order and case) in front of a key as ParseKey
 * reads it; "Ctrl++" is Ctrl+Plus. 1 read. */
static int ParseCombo(const char* v, uint32_t* key, uint32_t* mods)
{
    char text[40];
    size_t n = 0;
    while (!KeyEnd(v[n]) && n < sizeof text - 1) n++;
    memcpy(text, v, n);
    text[n] = 0;
    uint32_t m = 0;
    char* part = text;
    for (;;)
    {
        char* plus = strchr(part, '+');
        if (plus == NULL) break;
        if (plus == part) /* "+" itself: the Plus key (the last part) */
            break;
        *plus = 0;
        if (_stricmp(part, "ctrl") == 0 || _stricmp(part, "control") == 0) m |= KEYMOD_CTRL;
        else if (_stricmp(part, "shift") == 0) m |= KEYMOD_SHIFT;
        else if (_stricmp(part, "alt") == 0) m |= KEYMOD_ALT;
        else return 0;
        part = plus + 1;
    }
    uint32_t k = strcmp(part, "+") == 0 ? VK_OEM_PLUS : strcmp(part, "-") == 0 ? VK_OEM_MINUS : ParseKey(part);
    if (k == 0) return 0;
    *key = k;
    *mods = m;
    return 1;
}

/* The old file's path: beside the mod and not in its folder (the folder's files are what co-op compares, a zip install
 * has no folder a player can edit, and an update replaces the folder). The mod's folder is mods\<folder>, or deeper for
 * a zip (mods\.unpacked\<zip>). */
static int OldSettingsPath(char* path, size_t size, wchar_t* wide, int wide_count)
{
    const char* folder = hf->mod_folder(self);
    if (folder == NULL || strlen(folder) + sizeof SETTINGS_NAME + 2 > size) return 0;
    strcpy(path, folder);
    char* mods = NULL;
    for (char* p = path; *p; p++)
    {
        if (*p == '/') *p = '\\';
        if (*p == '\\' && _strnicmp(p + 1, "mods", 4) == 0 && (p[5] == '\\' || p[5] == '/')) mods = p;
    }
    if (mods != NULL) mods[5] = 0; /* the last "\mods\" in the path: keep "...\mods" */
    else
    {
        char* slash = strrchr(path, '\\');
        if (slash == NULL) return 0;
        *slash = 0; /* the folder's parent */
    }
    strcat(path, "\\" SETTINGS_NAME);
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, wide_count) != 0;
}

/* The new file's path, and its folder (made when missing when `make` is set). */
static int SettingsPath(wchar_t* path, DWORD count, int make)
{
    wchar_t local[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || n + 64 >= count) return 0;
    wsprintfW(path, L"%s\\" SETTINGS_FOLDER, local);
    if (make) CreateDirectoryW(path, NULL);
    lstrcatW(path, L"\\more-stratagem-slots.ini");
    return 1;
}

/* A settings file's text, at most size - 1 bytes: 1 read, 0 not (*missing set when it is not there). */
static int ReadText(const wchar_t* path, char* text, DWORD size, int* missing)
{
    *missing = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        DWORD error = GetLastError();
        *missing = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
        if (!*missing) hf->log(self, "a settings file could not be opened (error %lu)", error);
        return 0;
    }
    DWORD got = 0;
    BOOL ok = ReadFile(file, text, size - 1, &got, NULL);
    CloseHandle(file);
    if (!ok) return 0;
    text[got] = 0;
    return 1;
}

/* Reads `name = value` lines into s. `where` names the file in the log. (A "kept" line from an earlier test build is
 * not read.) */
static void ParseSettings(char* text, Settings* s, const char* where)
{
    int old_hold = 0, old_per_row = 0;
    for (char* line = text; line != NULL && *line;)
    {
        char* end = strchr(line, '\n');
        if (end != NULL) *end = 0;
        while (*line == ' ' || *line == '\t') line++;
        char* eq = strchr(line, '=');
        if (*line != '#' && *line != ';' && eq != NULL)
        {
            char* key_end = eq;
            while (key_end > line && (key_end[-1] == ' ' || key_end[-1] == '\t')) key_end--;
            size_t key_len = (size_t)(key_end - line);
            const char* v = eq + 1;
            while (*v == ' ' || *v == '\t') v++;
            /* page keys: one letter or digit (its key), or a virtual-key code of two digits or more */
            int is_prev = key_len == 9 && memcmp(line, "page_prev", 9) == 0;
            int is_next = key_len == 9 && memcmp(line, "page_next", 9) == 0;
            int is_menu = key_len == 8 && memcmp(line, "menu_key", 8) == 0;
            int is_wheel = key_len == 10 && memcmp(line, "page_wheel", 10) == 0;
            int is_lock = key_len == 9 && memcmp(line, "page_lock", 9) == 0;
            int is_added = key_len == 10 && memcmp(line, "page_added", 10) == 0;
            int is_rearm = key_len == 10 && memcmp(line, "page_rearm", 10) == 0;
            int is_invert = key_len == 17 && memcmp(line, "page_wheel_invert", 17) == 0;
            int is_fold = key_len == 8 && memcmp(line, "collapse", 8) == 0;
            int is_animate = key_len == 16 && memcmp(line, "collapse_animate", 16) == 0;
            /* (page_hold, 0.1's setting with on as its default, is not read any more: every file made then has it on,
             * and the pages no longer need it) */
            if (key_len == 9 && memcmp(line, "page_hold", 9) == 0) old_hold = 1;
            /* (per_row, a setting until 0.3.0, neither: the rows are of four, as the game's own) */
            if (key_len == 7 && memcmp(line, "per_row", 7) == 0) old_per_row = 1;
            if (is_prev || is_next)
            {
                uint32_t code = ParseKey(v);
                if (code != 0) *(is_prev ? &s->key_prev : &s->key_next) = code;
            }
            else if (is_menu)
            {
                uint32_t key = 0, mods = 0;
                if (ParseCombo(v, &key, &mods)) s->menu_key = key, s->menu_mods = mods;
            }
            else if (is_wheel || is_lock || is_added || is_rearm || is_invert || is_fold || is_animate)
            {
                *(is_wheel ? &s->wheel : is_lock ? &s->page_lock : is_added ? &s->page_added : is_rearm ? &s->page_rearm :
                  is_fold ? &s->collapse : is_animate ? &s->collapse_animate : &s->wheel_invert) =
                    !(_strnicmp(v, "off", 3) == 0 || _strnicmp(v, "no", 2) == 0 || _strnicmp(v, "false", 5) == 0 || *v == '0');
            }
            else
            {
                uint32_t value = 0;
                int digits = 0;
                for (; *v >= '0' && *v <= '9'; v++)
                {
                    value = value * 10 + (uint32_t)(*v - '0');
                    digits = 1;
                    if (value > 1000) break;
                }
                if (digits && key_len == 5 && memcmp(line, "slots", 5) == 0) s->slots = value;
                else if (digits && key_len == 13 && memcmp(line, "collapse_rows", 13) == 0) s->collapse_rows = value;
            }
        }
        line = end != NULL ? end + 1 : NULL;
    }
    hf->log(self, "read %s: slots = %u, collapse_rows = %u (before limits), collapse %s, collapse_animate %s, page keys "
            "0x%02X / 0x%02X, menu_key 0x%02X (modifiers %u), page_wheel %s, page_wheel_invert %s, page_lock %s, "
            "page_added %s, "
            "page_rearm %s", where, s->slots, s->collapse_rows, s->collapse ? "on" : "off",
            s->collapse_animate ? "on" : "off", s->key_prev, s->key_next, s->menu_key, s->menu_mods,
            s->wheel ? "on" : "off", s->wheel_invert ? "on" : "off", s->page_lock ? "on" : "off",
            s->page_added ? "on" : "off", s->page_rearm ? "on" : "off");
    if (old_hold)
        hf->log(self, "page_hold in %s is not a setting any more and was not read: pages change at any time now. "
                "page_lock = on brings the old behaviour back", where);
    if (old_per_row)
        hf->log(self, "per_row in %s is not a setting any more and was not read: the rows are of four", where);
}

/* A key as the file writes it: the letter or digit, F1 to F24, Plus or Minus, or the virtual-key code. */
static void KeyText(uint32_t key, char* out)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) { out[0] = (char)key; out[1] = 0; }
    else if (key == VK_OEM_PLUS || key == VK_ADD) lstrcpyA(out, "Plus");
    else if (key == VK_OEM_MINUS || key == VK_SUBTRACT) lstrcpyA(out, "Minus");
    else if (key >= VK_F1 && key <= VK_F24) wsprintfA(out, "F%u", key - VK_F1 + 1);
    else wsprintfA(out, "%u", key);
}

/* Writes the settings file from g_own (a temporary file first, then put in its place): 1 written. */
static int WriteSettings(void)
{
    wchar_t path[MAX_PATH + 64], temp[MAX_PATH + 72];
    if (!SettingsPath(path, MAX_PATH + 64, 1)) return 0;
    char text[4096], prev[12], next[12], key[12], menu[40];
    KeyText(g_own.key_prev, prev);
    KeyText(g_own.key_next, next);
    KeyText(g_own.menu_key, key);
    uint32_t mods = g_own.menu_mods;
    wsprintfA(menu, "%s%s%s%s", (mods & KEYMOD_CTRL) ? "Ctrl+" : "", (mods & KEYMOD_SHIFT) ? "Shift+" : "",
              (mods & KEYMOD_ALT) ? "Alt+" : "", key);
    const Settings* s = &g_own;
    int n = snprintf(text, sizeof text,
        "# More Stratagem Slots\r\n"
        "\r\n"
        "%s"
        "\r\n"
        "# Stratagem slots in the loadout, 4 to 20. Those that don't fit in the game's stratagem list are split into pages.\r\n"
        "# With 4 the loadout screen stays the game's default, leaving only the paging for what other mods add.\r\n"
        "# In co-op everyone has the host's number of slots.\r\n"
        "slots = %u\r\n"
        "\r\n"
        "# Loadout screen: a loadout of collapse_rows rows of four or more (2 to 5) shows its first row, and a bar that\r\n"
        "# shows and hides the others. With collapse off, every row always shows. With collapse_animate off, the rows\r\n"
        "# show and hide at once.\r\n"
        "collapse = %s\r\n"
        "collapse_rows = %u\r\n"
        "collapse_animate = %s\r\n"
        "\r\n"
        "# Keys for the previous and next page, while the stratagem list is open: a letter, a digit, or a Windows\r\n"
        "# virtual-key code.\r\n"
        "page_prev = %s\r\n"
        "page_next = %s\r\n"
        "\r\n"
        "# The mouse wheel switches pages too: wheel up is the next page, or the previous one with page_wheel_invert on.\r\n"
        "page_wheel = %s\r\n"
        "page_wheel_invert = %s\r\n"
        "\r\n"
        "# Pages, each on or off:\r\n"
        "# page_lock: no switching while a stratagem is in your hand or being called in. In co-op the host's is used.\r\n"
        "# page_added: stratagems that other mods add during a mission go after your pages, not on every page.\r\n"
        "# page_rearm: Eagle Rearm shows on every page once an Eagle has spent a use, not only on pages with an Eagle.\r\n"
        "page_lock = %s\r\n"
        "page_added = %s\r\n"
        "page_rearm = %s\r\n"
        "\r\n"
        "# The keys that open and close the settings menu, a key as for the page keys, F1 to F24, Plus or Minus,\r\n"
        "# with Ctrl+, Shift+ or Alt+ in front if you like (Ctrl+Plus, Ctrl+Shift+M, F7).\r\n"
        "menu_key = %s\r\n",
        g_old_file ? "#\r\n"
                     "# This file was autogenerated from the more-stratagem-slots.ini file in your HellForge mods folder.\r\n" : "",
        s->slots, s->collapse ? "on" : "off", s->collapse_rows, s->collapse_animate ? "on" : "off", prev, next,
        s->wheel ? "on" : "off", s->wheel_invert ? "on" : "off", s->page_lock ? "on" : "off",
        s->page_added ? "on" : "off", s->page_rearm ? "on" : "off", menu);
    if (n <= 0 || n >= (int)sizeof text) return 0;
    wsprintfW(temp, L"%s.tmp", path);
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        LOG_ONCE(LOG_SETTINGS, "the settings file could not be written (error %lu)", GetLastError());
        return 0;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(file, text, (DWORD)n, &written, NULL) && written == (DWORD)n;
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING);
    if (!ok)
    {
        LOG_ONCE(LOG_SETTINGS, "the settings file could not be written (error %lu)", GetLastError());
        DeleteFileW(temp);
        return 0;
    }
    return 1;
}

/* At the start: the defaults, then the settings file, then the old file over it when it is there (and the new file
 * written from them, with a note that says so). A missing settings file is written with the defaults. */
static void LoadSettings(void)
{
    static char text[4096]; /* (not on the stack: init runs on HellForge's thread) */
    g_own = kDefaults;
    g_old_file = 0;
    wchar_t path[MAX_PATH + 64];
    int missing = 1, have_path = SettingsPath(path, MAX_PATH + 64, 0);
    if (!have_path) hf->log(self, "no %%LOCALAPPDATA%% for the settings file; it is neither read nor written");
    else if (ReadText(path, text, sizeof text, &missing))
        ParseSettings(text, &g_own, "the settings file (hariyomari\\" SETTINGS_NAME " in the game's AppData)");
    char old_path[1024];
    wchar_t old_wide[1024];
    int old_missing = 1;
    if (OldSettingsPath(old_path, sizeof old_path, old_wide, 1024) && ReadText(old_wide, text, sizeof text, &old_missing))
    {
        g_old_file = 1;
        ParseSettings(text, &g_own, old_path);
        hf->log(self, "%s is still there: its settings are copied into the settings file at every start, until it is "
                "deleted", old_path);
    }
    ClampSettings(&g_own);
    if (have_path && (g_old_file || missing))
    {
        if (WriteSettings())
            hf->log(self, "settings file %s (hariyomari\\" SETTINGS_NAME " in the game's AppData; userdata\\"
                    "environment\\Local in the HellForge folder)", g_old_file ? "written from the old file's settings" :
                    "written with the defaults");
    }
}

/* ---- the host's settings ----------------------------------------------------------------------------------------- */

/* In co-op the host's slots and page_lock are everyone's. The host puts its own in a row of the mod's shared table
 * (SDK 16: HellForge gives a player who joins later every row when they join); a joined player uses the row's while it
 * is there, and their own again once solo or hosting. Their own are never changed by it. */
#define HOST_ROW_KEY 0x5453484D5353ull /* "MSSHST" */
#define HOST_MAGIC 0x3148534Du         /* "MSH1" */
#define SYNC_EVERY_MS 250u
#define SHARE_RETRY_MS 5000u
typedef struct { uint32_t magic, slots, page_lock; } HostRow;
static int g_can_share;      /* this HellForge has the shared table and the session's role */
static int g_host_on;        /* joined, with the host's row: its settings are in force */
static uint32_t g_host_slots;
static int g_host_lock;
static uint32_t g_role = HF_SESSION_SOLO;

static void SyncHost(void)
{
    if (!g_can_share) return;
    HfSession session;
    memset(&session, 0, sizeof session);
    hf->session(self, &session);
    static HostRow shared;          /* the row this machine set as host, for this session version */
    static uint32_t version = 0xFFFFFFFFu;
    static ULONGLONG refused_at;
    if (session.version != version || session.role != g_role)
    {
        if (session.role != g_role)
            LOG_ONCE(LOG_SETTINGS, "co-op: %s", session.role == HF_SESSION_HOST ? "hosting; this machine's slots and "
                     "page_lock are everyone's" : session.role == HF_SESSION_JOINER ? "joined; the host's slots and "
                     "page_lock apply" : "solo; this machine's own settings apply");
        version = session.version;
        g_role = session.role;
        memset(&shared, 0, sizeof shared);
        refused_at = 0;
    }
    int on = 0;
    if (g_role == HF_SESSION_HOST)
    {
        HostRow row = { HOST_MAGIC, g_own.slots, g_own.page_lock };
        ULONGLONG ms = GetTickCount64();
        if (memcmp(&row, &shared, sizeof row) != 0 && (refused_at == 0 || ms - refused_at >= SHARE_RETRY_MS))
        {
            if (hf->share_set(self, HOST_ROW_KEY, &row, sizeof row) == 0)
            {
                shared = row;
                refused_at = 0;
                LOG_ONCE(LOG_SETTINGS, "co-op: shared slots = %u, page_lock %s with the lobby", row.slots,
                         row.page_lock ? "on" : "off");
            }
            else
            {
                refused_at = ms; /* the loader's log says why; tried again later */
                LOG_ONCE(LOG_SETTINGS, "co-op: the shared table refused this machine's settings; tried again in %u s",
                         SHARE_RETRY_MS / 1000);
            }
        }
    }
    else if (g_role == HF_SESSION_JOINER)
    {
        HostRow row;
        memset(&row, 0, sizeof row);
        if (hf->share_get(self, HOST_ROW_KEY, &row, sizeof row) == sizeof row && row.magic == HOST_MAGIC)
        {
            on = 1;
            uint32_t slots = Clamp(row.slots, GAME_SLOTS, MAX_SLOTS);
            if (!g_host_on || slots != g_host_slots || (row.page_lock != 0) != g_host_lock)
                LOG_ONCE(LOG_SETTINGS, "co-op: the host's settings: slots = %u, page_lock %s", slots,
                         row.page_lock ? "on" : "off");
            g_host_slots = slots;
            g_host_lock = row.page_lock != 0;
        }
    }
    if (g_host_on && !on) LOG_ONCE(LOG_SETTINGS, "co-op: no host's settings now; this machine's own apply");
    g_host_on = on;
}

/* ---- settings in force ------------------------------------------------------------------------------------------- */

/* The globals from g_own and the host's row. The page keys, the wheel, page_rearm and the collapse settings at any
 * time; slots, page_lock and page_added outside a mission (and its loading) only, the host's too, so the pages play a
 * mission with what they started it with. Open loadout cards follow the count. It goes above 4 only with the loadout
 * screen's code known; its hooks go in the first time it does. */
static void InstallLoadoutHooks(HfMod* mod);
static int g_ticking;    /* Tick is registered */
static int g_code_checked; /* GameLoaded checked the game's code */
static volatile LONG g_in_game; /* a mission or its loading (Tick): slots, page_lock and page_added wait */

static int InGame(void)
{
    uint32_t state = hf->game_state(self);
    return state == HF_STATE_MISSION || state == HF_STATE_PREPARE_MISSION;
}

static void ApplySettings(int start)
{
    const Settings* s = &g_own;
    g_key_prev = s->key_prev;
    g_key_next = s->key_next;
    g_wheel_invert = s->wheel_invert;
    g_fold_set = s->collapse;
    g_fold_rows = s->collapse_rows;
    g_fold_animate = s->collapse_animate;
    if (s->wheel != g_wheel_on)
    {
        g_wheel_on = s->wheel;
        if (g_wheel_on && g_hooked && g_ticking) StartWheel(); /* off: Tick stops taking the wheel (the thread stays) */
    }
    if (!start && s->page_rearm != g_page_rearm)
        LOG_ONCE(LOG_SETTINGS, "page_rearm %s", s->page_rearm ? "on" : "off");
    g_page_rearm = s->page_rearm;
    if (!start && InGame()) return; /* the rest after the mission (asked again at every sync) */

    uint32_t slots = g_host_on ? g_host_slots : s->slots;
    if (slots > GAME_SLOTS && g_code_checked && !g_loadout_code)
    {
        LOG_ONCE(LOG_SETTINGS, "slots = %u, but the loadout screen's code is not the one this mod knows: 4 slots", slots);
        slots = GAME_SLOTS;
    }
    if (slots != g_slots)
    {
        if (!start)
            LOG_ONCE(LOG_SETTINGS, "slots: %u -> %u (%s); open loadout cards follow", g_slots, slots,
                     g_host_on ? "the host's" : "this machine's");
        g_slots = slots;
        g_extra = slots - GAME_SLOTS;
    }
    if (g_extra != 0 && g_hooked && !g_loadout_hooked && g_loadout_code) InstallLoadoutHooks(self);

    int lock = g_host_on ? g_host_lock : s->page_lock;
    if (!start && (lock != g_page_lock || s->page_added != g_page_added))
        LOG_ONCE(LOG_SETTINGS, "page_lock %s, page_added %s", lock ? "on" : "off", s->page_added ? "on" : "off");
    g_page_lock = lock;
    g_page_added = s->page_added;
}

/* The count control's: not there while joined (the host's count is everyone's), and off during a mission. */
static int CountHidden(void) { return g_role == HF_SESSION_JOINER; }
static int CountLocked(void) { return CountHidden() || g_host_on || InGame(); }

/* The count control: the player's own slots set, saved and in force at once (every open card follows). 1 if it
 * changed. */
static void MenuPublish(void);
static uint32_t OwnSlots(void) { return g_own.slots; }
static int SetCount(uint32_t slots)
{
    if (CountLocked() || slots < GAME_SLOTS || slots > MAX_SLOTS || slots == g_own.slots) return 0;
    g_own.slots = slots;
    WriteSettings();
    ApplySettings(0);
    MenuPublish();
    LOG_ONCE(LOG_SETTINGS, "count control: slots = %u (saved)", g_own.slots);
    return 1;
}

/* Every game update: the menu's Apply (saved, then in force), and the
 * host's settings and those in force every SYNC_EVERY_MS. */
static int MenuTake(Settings* out);
static void MenuPublish(void);
static void MenuKeyTick(void);
static void SettingsTick(void)
{
    static ULONGLONG synced;
    InterlockedExchange(&g_in_game, InGame());
    MenuKeyTick();
    Settings asked;
    int apply = MenuTake(&asked);
    if (apply)
    {
        ClampSettings(&asked);
        asked.unused = 0;
        g_own = asked;
        int saved = WriteSettings();
        LOG_ONCE(LOG_SETTINGS, "settings menu: applied%s; slots = %u, collapse %s (%u rows), page keys 0x%02X / 0x%02X, "
                 "page_wheel %s%s, page_lock %s, page_added %s, page_rearm %s", saved ? " and saved" : " (not saved)",
                 g_own.slots, g_own.collapse ? "on" : "off", g_own.collapse_rows, g_own.key_prev, g_own.key_next,
                 g_own.wheel ? "on" : "off", g_own.wheel_invert ? " (inverted)" : "", g_own.page_lock ? "on" : "off",
                 g_own.page_added ? "on" : "off", g_own.page_rearm ? "on" : "off");
    }
    ULONGLONG ms = GetTickCount64();
    if (!apply && ms - synced < SYNC_EVERY_MS) return;
    synced = ms;
    SyncHost();
    ApplySettings(0);
    MenuPublish();
}

/* ---- the settings menu ------------------------------------------------------------------------------------------- */

/* A screen over the game (SDK 17: add_screen) with every setting and Apply, opened and closed with menu_key (Ctrl+Plus
 * by default). A screen's own key can't have Ctrl, Shift or Alt, so the screen has none and MenuKeyTick watches the
 * keys; a new one works at once. It opens anywhere; during a mission and its loading, Apply saves everything and the
 * slots, page lock and added stratagems wait for the mission's end (their rows say so, see ApplySettings). It is drawn
 * on HellForge's render thread and never calls the game: it edits a draft (m_*, the render thread's own), Apply hands
 * the draft to Tick (g_apply, under g_menu_lock), and Tick saves it, applies it and shows the result back (g_view). It
 * dims the game behind it but leaves it moving (no backdrop: that is a still of the frame the screen opened on). */
static int g_menu_id;                  /* add_screen's id; 0: no menu */
static volatile LONG g_menu_open;      /* between opened(1) and opened(0) */
static volatile LONG g_menu_capturing; /* a key row waits for a key: the menu's keys then don't close it */
static SRWLOCK g_menu_lock = SRWLOCK_INIT;
typedef struct
{
    Settings own;         /* the player's own, saved */
    int host_on, hosting, old_file;
    uint32_t host_slots;
    int host_lock;
    int apply_pending;
} MenuView;
static MenuView g_view;   /* Tick writes it */
static Settings g_apply;  /* the menu writes it */
static int g_apply_pending;

static Settings m_draft;  /* render thread */
static int m_capture = -1; /* the key row waiting for a key, or -1 */
static float m_saved;     /* seconds "SAVED" still shows */

/* Tick: g_view from the settings now. */
static void MenuPublish(void)
{
    if (g_menu_id == 0) return;
    AcquireSRWLockExclusive(&g_menu_lock);
    g_view.own = g_own;
    g_view.host_on = g_host_on;
    g_view.hosting = g_role == HF_SESSION_HOST;
    g_view.old_file = g_old_file;
    g_view.host_slots = g_host_slots;
    g_view.host_lock = g_host_lock;
    g_view.apply_pending = g_apply_pending;
    ReleaseSRWLockExclusive(&g_menu_lock);
}

/* Tick: the menu's Apply, if it was pressed. */
static int MenuTake(Settings* out)
{
    int taken = 0;
    AcquireSRWLockExclusive(&g_menu_lock);
    if (g_apply_pending)
    {
        *out = g_apply;
        g_apply_pending = 0;
        taken = 1;
    }
    ReleaseSRWLockExclusive(&g_menu_lock);
    return taken;
}

/* The key is down: Plus and Minus on the main keyboard or the numpad. */
static int KeyDown(uint32_t key)
{
    if ((GetAsyncKeyState((int)key) & 0x8000) != 0) return 1;
    if (key == VK_OEM_PLUS) return (GetAsyncKeyState(VK_ADD) & 0x8000) != 0;
    if (key == VK_OEM_MINUS) return (GetAsyncKeyState(VK_SUBTRACT) & 0x8000) != 0;
    return 0;
}

static uint32_t ModsDown(void)
{
    return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? KEYMOD_CTRL : 0) |
           ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? KEYMOD_SHIFT : 0) |
           ((GetAsyncKeyState(VK_MENU) & 0x8000) ? KEYMOD_ALT : 0);
}

/* Tick: the menu's keys (the key pressed with exactly its modifiers, the game in front) open or close it. */
static void MenuKeyTick(void)
{
    static int was;
    if (g_menu_id == 0) return;
    int down = GameFocused() && KeyDown(g_own.menu_key) && ModsDown() == g_own.menu_mods;
    if (down && !was && !g_menu_capturing) hf->screen_show(self, g_menu_id, g_menu_open ? 0 : 1);
    was = down;
}

enum { ROW_SLOTS, ROW_COLLAPSE, ROW_COLLAPSE_ROWS, ROW_COLLAPSE_ANIMATE, ROW_PREV, ROW_NEXT, ROW_WHEEL, ROW_INVERT,
       ROW_LOCK, ROW_ADDED, ROW_REARM, ROW_MENU_KEY, ROW_COUNT };
enum { KIND_STEP, KIND_TOGGLE, KIND_KEY };
/* Lower case throughout, as the menu shows it. */
static const struct { const char* label; const char* tip; int kind; } kRows[ROW_COUNT] = {
    { "stratagem slots", "slots in the loadout, clamped from 4 to 20. stratagems that don't fit in the stratagem list "
      "are split into pages.", KIND_STEP },
    { "collapse large loadouts", "a large loadout shows only its first row, with a bar under it that shows and hides "
      "the other rows.", KIND_TOGGLE },
    { "rows to collapse", "how many rows of four a loadout needs before it collapses.", KIND_STEP },
    { "animate the collapse", "the rows open and close over a moment. when off, they show and hide at once.",
      KIND_TOGGLE },
    { "previous page key", "the key that goes to the previous page while the stratagem list is open.",
      KIND_KEY },
    { "next page key", "the key that goes to the next page while the stratagem list is open.",
      KIND_KEY },
    { "mouse wheel", "use the mouse wheel to switch pages while the stratagem list is open.", KIND_TOGGLE },
    { "invert the mouse wheel", "wheel up goes to the previous page and wheel down to the next.", KIND_TOGGLE },
    { "page lock", "stops you from switching pages while a stratagem is in your hand or being called in.",
      KIND_TOGGLE },
    { "added stratagems in pages", "stratagems that other mods add during a mission go in pages after yours instead "
      "of on every page.", KIND_TOGGLE },
    { "eagle rearm on every page", "shows eagle rearm on every page once an eagle has spent a use.", KIND_TOGGLE },
    { "settings menu key", "the key that opens and closes this menu, with or without modifier keys.", KIND_KEY },
};

/* The rows that wait for the mission's end (ApplySettings), and those the host sets for everyone in co-op. */
static int RowWaits(int row) { return row == ROW_SLOTS || row == ROW_LOCK || row == ROW_ADDED; }
static int RowShared(int row) { return row == ROW_SLOTS || row == ROW_LOCK; }

static uint8_t* RowFlag(Settings* s, int row)
{
    switch (row)
    {
    case ROW_COLLAPSE: return &s->collapse;
    case ROW_COLLAPSE_ANIMATE: return &s->collapse_animate;
    case ROW_WHEEL: return &s->wheel;
    case ROW_INVERT: return &s->wheel_invert;
    case ROW_LOCK: return &s->page_lock;
    case ROW_ADDED: return &s->page_added;
    default: return &s->page_rearm;
    }
}

static void KeyName(uint32_t key, char* out, int size)
{
    if (key >= 'A' && key <= 'Z') { out[0] = (char)(key - 'A' + 'a'); out[1] = 0; return; }
    if (key >= '0' && key <= '9') { out[0] = (char)key; out[1] = 0; return; }
    if (key == VK_OEM_PLUS) { lstrcpynA(out, "plus", size); return; }
    if (key == VK_OEM_MINUS) { lstrcpynA(out, "minus", size); return; }
    LONG code = (LONG)(MapVirtualKeyA(key, MAPVK_VK_TO_VSC) << 16);
    if ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE || key == VK_DIVIDE ||
        key == VK_NUMLOCK || key == VK_RCONTROL || key == VK_RMENU)
        code |= 1 << 24; /* an extended key */
    if ((code >> 16) == 0 || GetKeyNameTextA(code, out, size) <= 0) wsprintfA(out, "key %u", key);
    CharLowerA(out);
}

/* The menu's keys as the menu shows them: "ctrl + plus". */
static void ComboName(uint32_t key, uint32_t mods, char* out, int size)
{
    char name[32];
    KeyName(key, name, sizeof name);
    wsprintfA(out, "%s%s%s%s", (mods & KEYMOD_CTRL) ? "ctrl + " : "", (mods & KEYMOD_SHIFT) ? "shift + " : "",
              (mods & KEYMOD_ALT) ? "alt + " : "", name);
    out[size - 1] = 0;
}

static int IsModifier(uint32_t key)
{
    return key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU || (key >= VK_LSHIFT && key <= VK_RMENU) ||
           key == VK_LWIN || key == VK_RWIN;
}

/* A row's default, as the hover card shows it. */
static void RowDefault(int row, char* out, int size)
{
    const Settings* s = &kDefaults;
    if (row == ROW_SLOTS) wsprintfA(out, "%u", s->slots);
    else if (row == ROW_COLLAPSE_ROWS) wsprintfA(out, "%u", s->collapse_rows);
    else if (row == ROW_PREV) KeyName(s->key_prev, out, size);
    else if (row == ROW_NEXT) KeyName(s->key_next, out, size);
    else if (row == ROW_MENU_KEY) ComboName(s->menu_key, s->menu_mods, out, size);
    else lstrcpynA(out, *RowFlag((Settings*)s, row) ? "on" : "off", size);
}

/* The look: greys, the game's fonts, lower case; light grey for what is chosen, gold for the host's. */
#define MENU_TEXT HF_RGBA(207, 207, 207, 255)
#define MENU_TITLE HF_RGBA(218, 218, 218, 255)
#define MENU_DIM HF_RGBA(134, 137, 142, 255)
#define MENU_FAINT HF_RGBA(116, 119, 124, 255)
#define MENU_LINE HF_RGBA(52, 55, 59, 255)
#define MENU_GOLD HF_RGBA(194, 168, 78, 255)
#define MENU_NOTE HF_RGBA(214, 150, 80, 255)

static int Over(const HfInput* in, float x0, float y0, float x1, float y1)
{
    return in->x >= x0 && in->x < x1 && in->y >= y0 && in->y < y1;
}

/* Every size in the menu, in the screen's units (1080 high, whatever the resolution), times this. */
#define MENU_SCALE 1.17f
#define K(n) ((n) * MENU_SCALE)
#define MENU_HOT_LINE HF_RGBA(150, 153, 158, 255)    /* an outline under the mouse */
#define MENU_FOCUS_LINE HF_RGBA(214, 214, 214, 255)  /* ... and a box waiting for a key */

/* A box of the menu: 1 when it is clicked. Looks: 0 a plain box, 1 chosen (light), 2 an outline (an unchosen
 * choice), 3 the host's chosen, 4 off, 5 a plain box with the focus (waiting for a key). */
static int m_box_hit; /* render thread: the mouse is over a box this frame */
static int MenuBox(const HfDraw* d, const HfInput* in, float x0, float y0, float x1, float y1, const char* text,
                   int look)
{
    int enabled = look != 3 && look != 4;
    if (Over(in, x0, y0, x1, y1)) m_box_hit = 1; /* (on or off: not a place to drag the menu from) */
    int over = enabled && Over(in, x0, y0, x1, y1);
    HfColour fill, line, ink;
    float thick = 1.0f;
    uint32_t face = HF_FACE_BODY;
    switch (look)
    {
    case 1: fill = line = HF_RGBA(212, 212, 212, 255); ink = HF_RGBA(17, 17, 17, 255); face = HF_FACE_TITLE; break;
    case 2: fill = 0; line = HF_RGBA(68, 71, 76, 255); ink = HF_RGBA(133, 136, 141, 255); break;
    case 3: fill = line = HF_RGBA(92, 94, 98, 255); ink = HF_RGBA(26, 26, 26, 255); face = HF_FACE_TITLE; break;
    case 4: fill = 0; line = HF_RGBA(51, 54, 58, 255); ink = HF_RGBA(90, 93, 98, 255); break;
    default: fill = HF_RGBA(42, 44, 48, 255); line = HF_RGBA(68, 71, 76, 255); ink = MENU_TEXT; break;
    }
    if (over && look != 1)
    {
        line = MENU_HOT_LINE;
        ink = HF_RGBA(235, 235, 235, 255);
    }
    if (look == 5)
    {
        line = MENU_FOCUS_LINE;
        thick = 2.0f;
    }
    d->rect(x0, y0, x1, y1, fill, line, thick);
    d->text((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, text, K(13.0f), face, HF_ALIGN_CENTRE, ink);
    return over && (in->pressed & HF_MOUSE_LEFT) != 0;
}

/* The co-op mark: a small solid crown, centred at x, y. */
static void SharedMark(const HfDraw* d, float x, float y, HfColour colour)
{
    static const HfPoint kCrown[7] = { { 1.5f, 8.6f }, { 1.5f, 2.6f }, { 4.6f, 5.4f }, { 7.0f, 1.2f }, { 9.4f, 5.4f },
                                       { 12.5f, 2.6f }, { 12.5f, 8.6f } };
    HfPoint points[7];
    for (int i = 0; i < 7; i++) points[i] = (HfPoint){ x + K(kCrown[i].x - 7.0f), y + K(kCrown[i].y - 5.0f) };
    d->polygon(points, 7, colour);
}

/* The row's setting differs between two settings (the draft and what is saved: the row is marked " *"). */
static int RowChanged(const Settings* a, const Settings* b, int row)
{
    switch (row)
    {
    case ROW_SLOTS: return a->slots != b->slots;
    case ROW_COLLAPSE_ROWS: return a->collapse_rows != b->collapse_rows;
    case ROW_PREV: return a->key_prev != b->key_prev;
    case ROW_NEXT: return a->key_next != b->key_next;
    case ROW_MENU_KEY: return a->menu_key != b->menu_key || a->menu_mods != b->menu_mods;
    default: return *RowFlag((Settings*)a, row) != *RowFlag((Settings*)b, row);
    }
}

/* Text wrapped at spaces to `width` (drawn when `draw`): the y after its last line. */
static float MenuWrap(const HfDraw* d, float x, float y, float width, const char* text, float size, uint32_t face,
                      HfColour colour, int draw)
{
    char line[256];
    const char* rest = text;
    while (*rest)
    {
        size_t fit = 0, n = 0;
        while (rest[n] && n < sizeof line - 1)
        {
            size_t word = n;
            while (rest[word] == ' ') word++;
            while (rest[word] && rest[word] != ' ') word++;
            if (word >= sizeof line) break;
            memcpy(line, rest, word);
            line[word] = 0;
            if (fit != 0 && d->text_width(line, size, face) > width) break;
            fit = n = word;
        }
        if (fit == 0) fit = strlen(rest) < sizeof line - 1 ? strlen(rest) : sizeof line - 1;
        memcpy(line, rest, fit);
        line[fit] = 0;
        if (draw) d->text(x, y + size * 0.6f, line, size, face, HF_ALIGN_LEFT, colour);
        y += size * 1.35f;
        rest += fit;
        while (*rest == ' ') rest++;
    }
    return y;
}

/* A card at the mouse: a first line in the heavier face (light: the regular one, in the descriptions' grey, as the
 * version's release date has it), then (body not NULL) more in the regular one, wrapped. Kept on the screen. */
static void HoverCard(const HfDraw* d, const HfInput* in, const char* first, const char* body, int light)
{
    const float size = K(13.0f), line = size * 1.35f, inset = K(10.0f);
    const uint32_t face = light ? HF_FACE_BODY : HF_FACE_TITLE;
    float width = K(250.0f), inner = width - 2.0f * inset;
    if (body == NULL) width = d->text_width(first, size, face) + 2.0f * inset;
    float height = K(8.0f) + line + (body != NULL ? K(3.0f) + MenuWrap(d, 0, 0, inner, body, size, HF_FACE_BODY, 0, 0) :
                                     0.0f) + K(6.0f);
    float x = in->x + K(16.0f), y = in->y + K(20.0f);
    if (x + width > d->width - 4.0f) x = in->x - K(16.0f) - width;
    if (y + height > d->height - 4.0f) y = in->y - K(8.0f) - height;
    d->rect(x, y, x + width, y + height, HF_RGBA(27, 29, 32, 250), HF_RGBA(58, 60, 64, 255), 1.0f);
    d->text(x + inset, y + K(8.0f) + size * 0.6f, first, size, face, HF_ALIGN_LEFT,
            light ? HF_RGBA(167, 170, 174, 255) : HF_RGBA(228, 228, 228, 255));
    if (body != NULL)
        MenuWrap(d, x + inset, y + K(8.0f) + line + K(3.0f), inner, body, size, HF_FACE_BODY,
                 HF_RGBA(167, 170, 174, 255), 1);
}

static char g_version[24];  /* the mod's version, its release date and its id, from its manifest (MenuVersion), ""
                             * unknown */
static char g_released[24];
static char g_id[64];
static float m_wheel;       /* render thread: a wheel's part of a notch over a number */
static float m_move_x, m_move_y;   /* render thread: how far the menu was dragged from the middle (kept until the game
                                    * closes) */
static int m_dragging;             /* ... being dragged by its title line */
static float m_grab_x, m_grab_y;   /* ... the mouse's place then, less the move */

/* A string field of a small JSON object (the manifest's), into out; "" when it has none. */
static void JsonText(const char* json, const char* key, char* out, size_t size)
{
    char quoted[40];
    out[0] = 0;
    snprintf(quoted, sizeof quoted, "\"%s\"", key);
    const char* v = strstr(json, quoted);
    if (v != NULL) v = strchr(v + strlen(quoted), ':');
    if (v != NULL) v = strchr(v, '"');
    if (v == NULL) return;
    v++;
    size_t n = 0;
    while (v[n] && v[n] != '"' && n < size - 1) n++;
    memcpy(out, v, n);
    out[n] = 0;
}

/* The version beside the title, its release date (the version's hover card) and the mod's id (the title's): "version",
 * "released" (yyyy-mm-dd) and "id" in the mod's hellforge-mod.json, read once at the start. HellForge reads the fields
 * it knows and leaves the others ("released" is this mod's own, as is "author", which nothing reads). */
static void MenuVersion(void)
{
    const char* folder = hf->mod_folder(self);
    if (folder == NULL) return;
    char path[1024];
    wchar_t wide[1024];
    static char text[4096];
    int missing = 0;
    snprintf(path, sizeof path, "%s\\hellforge-mod.json", folder);
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) || !ReadText(wide, text, sizeof text, &missing)) return;
    JsonText(text, "version", g_version, sizeof g_version);
    JsonText(text, "released", g_released, sizeof g_released);
    JsonText(text, "id", g_id, sizeof g_id);
}

/* What the crown means, for its hover card: as the player is now. */
static const char* SharedTitle(const MenuView* v)
{
    return v->host_on ? "using host configuration" : "shared in co-op";
}
static const char* SharedBody(const MenuView* v)
{
    return v->host_on ? "this setting uses the host's value while you're in their lobby." :
           v->hosting ? "this setting applies to everyone in your lobby." :
                        "when you host, this setting applies to everyone in your lobby.";
}

static int MenuDraw(void* user, const HfDraw* d, const HfInput* in, float dt)
{
    (void)user;
    if (in->closing) return 0;
    MenuView v;
    AcquireSRWLockShared(&g_menu_lock);
    v = g_view;
    ReleaseSRWLockShared(&g_menu_lock);
    if (m_saved > 0.0f) m_saved -= dt;
    int in_game = g_in_game != 0;
    static const char kOldNote[] = "your settings file from before 0.4.0 is still in your hellforge mods folder "
                                   "(more-stratagem-slots.ini). its settings are copied over these each time the "
                                   "game starts, so anything you change here reverts when you restart. close the "
                                   "game and delete that file to keep your changes.";

    /* 575 units wide (460 times the scale), as tall as its rows, in the middle of the screen (1080 units high) */
    const float width = K(460.0f), pad = K(16.0f), row_h = K(26.0f), head_h = K(26.0f), ctl_w = K(92.0f);
    const float title_h = K(44.0f);
    float note_h = 0.0f;
    if (v.old_file) note_h = MenuWrap(d, 0, 0, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, 0, 0) + K(8.0f);
    const float height = title_h + 3.0f * head_h + ROW_COUNT * row_h + K(14.0f) + note_h + K(22.0f) + K(12.0f);
    /* dragged by its title line, and kept on the screen */
    if (m_dragging && !(in->down & HF_MOUSE_LEFT)) m_dragging = 0;
    if (m_dragging)
    {
        m_move_x = in->x - m_grab_x;
        m_move_y = in->y - m_grab_y;
    }
    float max_x = (d->width - width) * 0.5f, max_y = (d->height - height) * 0.5f;
    if (max_x < 0.0f) max_x = 0.0f;
    if (max_y < 0.0f) max_y = 0.0f;
    m_move_x = m_move_x < -max_x ? -max_x : m_move_x > max_x ? max_x : m_move_x;
    m_move_y = m_move_y < -max_y ? -max_y : m_move_y > max_y ? max_y : m_move_y;
    const float left = (d->width - width) * 0.5f + m_move_x, right = left + width;
    const float top = (d->height - height) * 0.5f + m_move_y;
    const float bottom = top + height, ctl_x = right - pad - ctl_w;
    m_box_hit = 0;
    int hit = 0; /* the mouse is over something of the menu's this frame (a box, a row, a card's place): no drag */
    d->rect(0.0f, 0.0f, d->width, d->height, HF_RGBA(0, 0, 0, 107), 0, 0.0f); /* the game goes on behind */
    d->rect(left, top, right, bottom, HF_RGBA(12, 13, 15, 240), HF_RGBA(44, 46, 50, 255), 1.0f);

    /* the title and the version, centred together; the version's hover card has its release date */
    const char* card_first = NULL; /* the hover card: first line, and its body (NULL: none) */
    const char* card_body = NULL;
    int card_light = 0; /* ... its first line in the regular face, dimmed (the version's release date) */
    char card_text[64];
    float title_w = d->text_width("more stratagem slots", K(18.0f), HF_FACE_TITLE);
    float version_w = g_version[0] ? d->text_width(g_version, K(13.0f), HF_FACE_BODY) : 0.0f;
    float gap = g_version[0] ? K(8.0f) : 0.0f;
    float tx = (left + right - title_w - gap - version_w) * 0.5f, ty = top + K(25.0f);
    d->text(tx, ty, "more stratagem slots", K(18.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, MENU_TITLE);
    if (g_id[0] && !m_dragging && Over(in, tx - K(2.0f), ty - K(11.0f), tx + title_w + K(2.0f), ty + K(11.0f)))
    {
        card_first = g_id; /* the title's hover card: the mod's id, as the version's has its date */
        card_light = 1;
    }
    if (g_version[0])
    {
        float vx = tx + title_w + gap;
        d->text(vx, ty + K(1.5f), g_version, K(13.0f), HF_FACE_BODY, HF_ALIGN_LEFT, MENU_FAINT);
        if (g_released[0] && !m_dragging &&
            Over(in, vx - K(2.0f), ty - K(9.0f), vx + version_w + K(2.0f), ty + K(9.0f)))
        {
            card_first = g_released;
            card_light = 1;
        }
    }

    /* a key for the row waiting for one: any key but Esc (it closes the menu), a mouse button or a modifier alone; the
     * menu key's row takes the modifiers held with it */
    if (m_capture >= 0)
        for (uint32_t i = 0; i < in->key_count && i < 16; i++)
        {
            uint32_t key = in->keys[i];
            if (key == VK_ESCAPE || key == 0 || key > 254 || key == VK_LBUTTON || key == VK_RBUTTON ||
                key == VK_MBUTTON || key == VK_XBUTTON1 || key == VK_XBUTTON2 || IsModifier(key))
                continue;
            if (key == VK_ADD) key = VK_OEM_PLUS;
            if (key == VK_SUBTRACT) key = VK_OEM_MINUS;
            if (m_capture == ROW_PREV) m_draft.key_prev = key;
            else if (m_capture == ROW_NEXT) m_draft.key_next = key;
            else
            {
                m_draft.menu_key = key;
                m_draft.menu_mods = ModsDown();
            }
            m_capture = -1;
            break;
        }
    int clicked = (in->pressed & HF_MOUSE_LEFT) != 0, used = 0;
    float y = top + title_h;
    for (int row = 0; row < ROW_COUNT; row++)
    {
        if (row == ROW_SLOTS || row == ROW_PREV || row == ROW_MENU_KEY) /* "- loadout ----------" */
        {
            const char* group = row == ROW_SLOTS ? "loadout" : row == ROW_PREV ? "paging" : "menu";
            float hy = y + head_h * 0.5f + K(2.0f), gx = left + pad + K(18.0f);
            d->rect(left + pad, hy, left + pad + K(10.0f), hy + K(1.0f), HF_RGBA(90, 93, 98, 255), 0, 0.0f);
            float gw = d->text(gx, hy, group, K(13.0f), HF_FACE_TITLE, HF_ALIGN_LEFT, MENU_DIM);
            d->rect(gx + gw + K(8.0f), hy, right - pad, hy + K(1.0f), MENU_LINE, 0, 0.0f);
            y += head_h;
        }
        int host = v.host_on && RowShared(row); /* the host's while joined */
        float y0 = y, y1 = y + row_h, cy = y + row_h * 0.5f, by0 = cy - K(10.0f), by1 = cy + K(10.0f);
        int on_row = !m_dragging && Over(in, left, y0, right, y1);
        if (on_row) hit = 1; /* a row is never a place to drag from */
        float name_x1 = ctl_x - K(6.0f); /* the card: the row up to its control (a gap short of it) */
        int on_name = on_row && in->x < name_x1;
        if (on_name) d->rect(left + 1.0f, y0, name_x1, y1, HF_RGBA(29, 31, 35, 255), 0, 0.0f);
        char name[48];
        wsprintfA(name, RowChanged(&m_draft, &v.own, row) ? "%s *" : "%s", kRows[row].label); /* not applied yet */
        float label = d->text(left + K(26.0f), cy, name, K(15.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                              host ? HF_RGBA(143, 146, 150, 255) : MENU_TEXT);
        int on_crown = 0;
        if (RowShared(row))
        {
            float mx = left + K(26.0f) + label + K(14.0f);
            SharedMark(d, mx, cy, host ? MENU_GOLD : MENU_FAINT);
            on_crown = on_row && Over(in, mx - K(10.0f), cy - K(9.0f), mx + K(10.0f), cy + K(9.0f));
        }
        if (on_crown)
        {
            card_first = SharedTitle(&v);
            card_body = SharedBody(&v);
        }
        else if (on_name)
        {
            lstrcpyA(card_text, "default ");
            RowDefault(row, card_text + 8, (int)sizeof card_text - 8);
            card_first = card_text;
            card_body = kRows[row].tip;
        }
        if (in_game && RowWaits(row) && !host)
            d->text(ctl_x - K(8.0f), cy, "applied after the mission", K(11.0f), HF_FACE_BODY, HF_ALIGN_RIGHT,
                    MENU_FAINT);
        char text[48];
        if (kRows[row].kind == KIND_STEP)
        {
            uint32_t* value = row == ROW_SLOTS ? &m_draft.slots : &m_draft.collapse_rows;
            uint32_t lo = row == ROW_SLOTS ? GAME_SLOTS : 2, hi = row == ROW_SLOTS ? MAX_SLOTS : MAX_SLOTS / PER_ROW;
            uint32_t shown = host ? v.host_slots : *value;
            /* the mouse wheel over the row: up adds one, as on the loadout card's control */
            if (on_row && !host && in->wheel != 0.0f)
            {
                m_wheel += in->wheel;
                for (; m_wheel >= 1.0f; m_wheel -= 1.0f) if (*value < hi) (*value)++;
                for (; m_wheel <= -1.0f; m_wheel += 1.0f) if (*value > lo) (*value)--;
            }
            if (MenuBox(d, in, ctl_x, by0, ctl_x + K(22.0f), by1, "-", !host && *value > lo ? 0 : 4))
            {
                (*value)--;
                used = 1;
            }
            if (MenuBox(d, in, ctl_x + K(70.0f), by0, ctl_x + ctl_w, by1, "+", !host && *value < hi ? 0 : 4))
            {
                (*value)++;
                used = 1;
            }
            float nx0 = ctl_x + K(25.0f), nx1 = ctl_x + K(67.0f);
            int hot = !host && Over(in, nx0, by0, nx1, by1); /* the number's box: an outline like a button's */
            d->rect(nx0, by0, nx1, by1, HF_RGBA(22, 23, 26, 255), hot ? MENU_HOT_LINE : HF_RGBA(68, 71, 76, 255), 1.0f);
            wsprintfA(text, "%u", shown);
            d->text((nx0 + nx1) * 0.5f, cy, text, K(13.0f), HF_FACE_TITLE, HF_ALIGN_CENTRE,
                    host ? HF_RGBA(108, 111, 116, 255) : HF_RGBA(214, 214, 214, 255));
        }
        else if (kRows[row].kind == KIND_TOGGLE)
        {
            uint8_t* flag = RowFlag(&m_draft, row);
            int on = host ? v.host_lock : *flag;
            int chosen = host ? 3 : 1, other = host ? 4 : 2;
            if (MenuBox(d, in, ctl_x, by0, ctl_x + K(44.5f), by1, "off", on ? other : chosen) && on)
            {
                *flag = 0;
                used = 1;
            }
            if (MenuBox(d, in, ctl_x + K(47.5f), by0, ctl_x + ctl_w, by1, "on", on ? chosen : other) && !on)
            {
                *flag = 1;
                used = 1;
            }
        }
        else
        {
            if (m_capture == row && row == ROW_MENU_KEY)
            {
                /* the modifiers held so far, as they are pressed: "ctrl + ..." */
                uint32_t mods = ModsDown();
                if (mods == 0) lstrcpyA(text, "press a key");
                else
                    wsprintfA(text, "%s%s%s...", (mods & KEYMOD_CTRL) ? "ctrl + " : "",
                              (mods & KEYMOD_SHIFT) ? "shift + " : "", (mods & KEYMOD_ALT) ? "alt + " : "");
            }
            else if (m_capture == row) lstrcpyA(text, "press a key");
            else if (row == ROW_MENU_KEY) ComboName(m_draft.menu_key, m_draft.menu_mods, text, sizeof text);
            else KeyName(row == ROW_PREV ? m_draft.key_prev : m_draft.key_next, text, sizeof text);
            if (MenuBox(d, in, ctl_x, by0, ctl_x + ctl_w, by1, text, m_capture == row ? 5 : 0))
            {
                m_capture = m_capture == row ? -1 : row;
                used = 1;
            }
        }
        y += row_h;
    }
    if (clicked && !used) m_capture = -1; /* a click elsewhere: no key after all */
    InterlockedExchange(&g_menu_capturing, m_capture >= 0);

    /* the old file's note, then the legend (its card says what the crown means) and the buttons */
    y += K(14.0f);
    if (v.old_file)
        y = MenuWrap(d, left + pad, y, width - 2.0f * pad, kOldNote, K(12.0f), HF_FACE_BODY, MENU_NOTE, 1) + K(8.0f);
    float fy0 = y, fy1 = y + K(22.0f), fcy = y + K(11.0f);
    SharedMark(d, left + pad + K(7.0f), fcy, v.host_on ? MENU_GOLD : MENU_FAINT);
    float legend_w = d->text(left + pad + K(18.0f), fcy, SharedTitle(&v), K(12.0f), HF_FACE_BODY, HF_ALIGN_LEFT,
                             v.host_on ? HF_RGBA(185, 164, 99, 255) : MENU_DIM);
    if (!m_dragging && Over(in, left + pad, fy0, left + pad + K(18.0f) + legend_w, fy1))
    {
        card_first = SharedTitle(&v);
        card_body = SharedBody(&v);
    }
    int changed = memcmp(&m_draft, &v.own, sizeof m_draft) != 0;
    float cx1 = right - pad, cx0 = cx1 - K(54.0f), ax1 = cx0 - K(6.0f), ax0 = ax1 - K(58.0f); /* close, apply */
    float dx1 = ax0 - K(6.0f), dx0 = dx1 - K(70.0f);                                          /* defaults */
    if (MenuBox(d, in, cx0, fy0, cx1, fy1, "close", 2)) hf->screen_show(self, g_menu_id, 0);
    if (MenuBox(d, in, ax0, fy0, ax1, fy1, m_saved > 0.0f ? "saved" : "apply",
                changed && !v.apply_pending ? 1 : 4))
    {
        AcquireSRWLockExclusive(&g_menu_lock);
        g_apply = m_draft;
        g_apply_pending = g_view.apply_pending = 1;
        ReleaseSRWLockExclusive(&g_menu_lock);
        m_saved = 2.0f;
    }
    if (MenuBox(d, in, dx0, fy0, dx1, fy1, "defaults", memcmp(&m_draft, &kDefaults, sizeof m_draft) != 0 ? 2 : 4))
        m_draft = kDefaults;

    /* a press on the menu where nothing takes it (the title line with the title and the version, the headers, the gaps,
     * the legend and the footer's middle) drags it: their hover cards take no click. Only the rows (crowns included)
     * and the boxes keep it. Known only now, with everything drawn */
    if (!m_dragging && (in->pressed & HF_MOUSE_LEFT) && Over(in, left, top, right, bottom) && !hit && !m_box_hit)
    {
        m_dragging = 1;
        m_grab_x = in->x - m_move_x;
        m_grab_y = in->y - m_move_y;
    }
    if (card_first != NULL) HoverCard(d, in, card_first, card_body, card_light); /* last: over everything */
    return 1;
}

static void MenuOpened(void* user, int open)
{
    (void)user;
    InterlockedExchange(&g_menu_open, open);
    if (!open)
    {
        InterlockedExchange(&g_menu_capturing, 0);
        return;
    }
    AcquireSRWLockShared(&g_menu_lock);
    m_draft = g_view.own;
    ReleaseSRWLockShared(&g_menu_lock);
    m_capture = -1;
    m_saved = 0.0f;
}

static void AddMenu(const HfApi* api, HfMod* mod)
{
    if (api->size < offsetof(HfApi, screen_show) + sizeof(void*))
    {
        api->log(mod, "no settings menu (HellForge without screens over the game): the settings file still works");
        return;
    }
    MenuVersion();
    /* no key of its own: MenuKeyTick opens and closes it (static: the docs say only its name is copied) */
    static const HfScreen screen = { sizeof(HfScreen), "More Stratagem Slots settings", 0, HF_SCREEN_MODAL, NULL,
                                     MenuDraw, MenuOpened, NULL };
    g_menu_id = api->add_screen(mod, &screen);
    char name[48];
    ComboName(g_own.menu_key, g_own.menu_mods, name, sizeof name);
    if (g_menu_id == 0) api->log(mod, "no settings menu (the screen was refused; modloader.log says why)");
    else api->log(mod, "settings menu: %s opens and closes it", name);
}

/* ---- start ------------------------------------------------------------------------------------------------------- */

/* What the game-loaded event found: which optional parts' code matched. Their hooks go in later, with the rest. */
static int g_label_code, g_eagle_code, g_follow_code, g_ball_code, g_park_code;

/* The loadout screen's hooks: with the rest when the count is above 4 then, else the first time it goes above 4 (until
 * then the loadout screen is the game's own). The commit first, so the record keeps its extra slots from the first
 * refresh on. A hook refused part of the way leaves the count at 4 from then on. */
static void InstallLoadoutHooks(HfMod* mod)
{
    static const struct { uint32_t rva; void* detour; void** original; } loadout_hooks[] = {
        { RVA_COMMIT, (void*)Commit, (void**)&g_commit },
        { RVA_BUILD_PANEL, (void*)BuildPanel, (void**)&g_build_panel },
        { RVA_REFRESH, (void*)Refresh, (void**)&g_refresh },
        { RVA_SET_FOCUS, (void*)HookSetFocus, (void**)&g_set_focus },
        { RVA_SET_SLOT, (void*)SetSlot, (void**)&g_set_slot },
        { RVA_PICKER_INPUT, (void*)PickerInput, (void**)&g_picker_input },
        { RVA_CLOSE_PICKER, (void*)ClosePicker, (void**)&g_close_picker },
        { RVA_OPEN_PICKER, (void*)OpenPicker, (void**)&g_open_picker },
        { RVA_HOVER, (void*)Hover, (void**)&g_hover },
        { RVA_NAV, (void*)Nav, (void**)&g_nav },
    };
    if (g_loadout_hooked || !g_loadout_code) return;
    ULONGLONG started = GetTickCount64();
    g_late_hooks = g_hooked; /* after the main hooks: a loadout screen may be up already */
    for (uint32_t i = 0; i < sizeof loadout_hooks / sizeof loadout_hooks[0]; i++)
        if (hf->hook(mod, game + loadout_hooks[i].rva, loadout_hooks[i].detour, loadout_hooks[i].original) != 0)
        {
            hf->log(mod, "a loadout screen hook was refused (the log says why): 4 slots from now on");
            g_loadout_code = 0;
            g_slots = GAME_SLOTS;
            g_extra = 0;
            return;
        }
    g_loadout_hooked = 1;
    if (g_late_hooks && g_ticking) StartWheel(); /* for the count control */
    if (g_late_hooks)
        hf->log(mod, "loadout screen hooks in after %u ms (the count went above 4); a loadout screen up now gets its "
                "extra slots the next time it opens", (unsigned)(GetTickCount64() - started));
}

/* Every hook, in one go. Not in the game-loaded event: HellForge sends that event to the mods one after another on its
 * watch thread, beside the game, and only after the last one moves the game's projectile list to where the projectiles
 * mods added are. Each hook takes 30-90 ms (the game's threads are stopped for it), so this mod's took 0.7-2 s there,
 * and on a slow PC the game reached the title screen first and read an added projectile from the old list (issue #7).
 * None of these is needed before the ship: the loadout screen, ready-up and the mission come after it. */
static void InstallHooks(HfMod* mod)
{
    g_hook_tried = 1;
    ULONGLONG started = GetTickCount64();
    /* The guards on the game's limit of 16 and the pages first, then (with extra slots) the commit, so the record keeps
     * its extra slots from the first refresh on. At slots = 4 only the first: the loadout screen stays the game's. */
    static const struct { uint32_t rva; void* detour; void** original; } hooks[] = {
        { RVA_AUGMENT, (void*)Augment, (void**)&g_augment },
        { RVA_RESET, (void*)Reset, (void**)&g_reset },
        { RVA_LOAD_ASSETS, (void*)LoadAssets, (void**)&g_load_assets },
        { RVA_ACTIVATE, (void*)Activate, (void**)&g_activate },
        { RVA_LIST_OPEN, (void*)ListOpen, (void**)&g_list_open },
        { RVA_COPY_LOADOUT, (void*)CopyLoadout, (void**)&g_copy_loadout },
    };
    for (uint32_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (hf->hook(mod, game + hooks[i].rva, hooks[i].detour, hooks[i].original) != 0) return; /* the log says why */
    if (g_extra != 0) InstallLoadoutHooks(mod);
    g_label_ok = g_label_code &&
                 hf->hook(mod, game + RVA_LIST_UPDATE, (void*)ListUpdate, (void**)&g_list_update) == 0;
    int eagles = g_eagle_code;
    if (eagles)
    {
        static const struct { uint32_t rva; void* detour; void** original; } eagle_hooks[] = {
            { RVA_COOLDOWN, (void*)Cooldown, (void**)&g_cooldown },
            { RVA_COOLDOWN_SYSTEMS, (void*)CooldownSystems, (void**)&g_cooldown_systems },
            { RVA_EAGLES_SPENT, (void*)EaglesSpent, (void**)&g_eagles_spent },
            { RVA_EAGLES_USED, (void*)EaglesUsed, (void**)&g_eagles_used },
        };
        for (uint32_t i = 0; i < sizeof eagle_hooks / sizeof eagle_hooks[0] && eagles; i++)
            if (hf->hook(mod, game + eagle_hooks[i].rva, eagle_hooks[i].detour, eagle_hooks[i].original) != 0)
                eagles = 0; /* the log says why; the hooks made stay, and do nothing without g_eagles_ok */
        g_eagles_ok = eagles;
    }
    /* following a stratagem in hand reads the in-hand records the Eagles' code finds, and writes their row */
    g_follow_ok = g_eagles_ok && g_follow_code;
    if (!g_follow_ok && !g_page_lock)
        hf->log(mod, "page_lock = off, but the pages can't follow a stratagem in hand here: they are locked while one is "
                "in hand or being called in");
    int ball = g_follow_ok && g_ball_code &&
               hf->hook(mod, game + RVA_BALL_ENDED, (void*)BallEnded, (void**)&g_ball_ended) == 0; /* the log says why */
    /* parking asks in the label's hook and tells a loadout's stratagems by the Eagles' table */
    g_park_ok = g_label_ok && g_eagles_ok && g_park_code;
    if (g_park_ok) g_available = (AvailableFn)(game + RVA_AVAILABLE);
    if (g_ticking) StartWheel(); /* (page_wheel off: none until it is turned on) */
    g_hooked = 1;
    hf->log(mod, "ready (hooks in after %u ms): %u stratagem slots%s, fold strip %s, page label %s, Eagles across pages "
            "%s, mouse wheel %s, parking %s, pages %s, thrown stratagem's end %s",
            (unsigned)(GetTickCount64() - started), g_slots,
            g_extra == 0 ? " (the game's loadout screen until the count goes above 4; pages for what other mods add)" :
            !g_loadout_hooked ? " (loadout screen hooks refused: the game's)" : "",
            !g_fold_on ? "off" : g_frame_on ? "on" : "on (no outline)",
            g_label_ok ? "on" : "off",
            g_eagles_ok ? "on" : "off", g_wheel_thread != NULL ? "on" : "off", g_park_ok ? "on" : "off",
            Following() ? "follow a stratagem in hand" : "locked while a stratagem is in hand or being called in",
            ball ? "hooked" : "not hooked");
}

/* The game's code is ready: check it, and leave the hooks for the ship (InstallHooks). Only reads here, so HellForge's
 * watch thread moves on at once. */
static void GameLoaded(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    game = hf->module_base("game.dll", NULL);
    if (game == 0) return;
    for (uint32_t i = 0; i < CODE_COUNT; i++)
        if (!hf->code_matches(game + kCode[i].rva, kCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?); nothing changed",
                    kCode[i].name, kCode[i].rva);
            return;
        }
    /* the loadout screen's: checked whatever the count, as it may go above 4 later */
    g_loadout_code = 1;
    for (uint32_t i = 0; i < LOADOUT_CODE_COUNT && g_loadout_code; i++)
        if (!hf->code_matches(game + kLoadoutCode[i].rva, kLoadoutCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?): the loadout screen "
                    "stays the game's, with 4 slots; the pages still work", kLoadoutCode[i].name, kLoadoutCode[i].rva);
            g_loadout_code = 0;
        }
    if (g_loadout_code && hf->code_matches(game + RVA_COMMIT_BROADCAST, kCommitBroadcastCode))
        commit_broadcast = (CommitBroadcastFn)(game + RVA_COMMIT_BROADCAST);
    else if (g_loadout_code)
        hf->log(mod, "the game's card commit (0x%X) is not the code this mod knows: a lower count cuts a loadout down at "
                "the player's next pick", RVA_COMMIT_BROADCAST);
    g_code_checked = 1;
    if (!g_loadout_code && g_extra != 0) g_slots = GAME_SLOTS, g_extra = 0; /* (ApplySettings keeps it so) */
    widget_init = (WidgetInitFn)(game + RVA_WIDGET_INIT);
    widget_set_type = (WidgetSetTypeFn)(game + RVA_WIDGET_SET_TYPE);
    node_set_position = (NodeVec2Fn)(game + RVA_NODE_SET_POSITION);
    node_set_pivot = (NodeVec2Fn)(game + RVA_NODE_SET_PIVOT);
    node_set_anchor = (NodeVec2Fn)(game + RVA_NODE_SET_ANCHOR);
    node_add_child = (NodeAddChildFn)(game + RVA_NODE_ADD_CHILD);
    node_set_size = (NodeVec2Fn)(game + RVA_NODE_SET_SIZE);
    special_mode = (SpecialModeFn)(game + RVA_SPECIAL_MODE);
    stable_to_type = (StableToTypeFn)(game + RVA_STABLE_TO_TYPE);
    play_sound = (PlaySoundFn)(game + RVA_PLAY_SOUND);
    input_index = (InputIndexFn)(game + RVA_INPUT_INDEX);
    nav_dir = (NavDirFn)(game + RVA_NAV_DIR);
    cursor_over = (CursorOverFn)(game + RVA_CURSOR_OVER);
    apply_state = (ApplyStateFn)(game + RVA_APPLY_STATE);
    is_hovered = (IsHoveredFn)(game + RVA_IS_HOVERED);

    g_label_code = 1;
    for (uint32_t i = 0; i < LABEL_CODE_COUNT && g_label_code; i++)
        if (!hf->code_matches(game + kLabelCode[i].rva, kLabelCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: no page label (the pages still work)",
                    kLabelCode[i].name, kLabelCode[i].rva);
            g_label_code = 0;
        }
    if (g_label_code)
    {
        text_init = (NodeFn)(game + RVA_TEXT_INIT);
        text_font = (TextFontFn)(game + RVA_TEXT_FONT);
        node_layout = (NodeFn)(game + RVA_NODE_LAYOUT);
        text_changed = (NodeFn)(game + RVA_TEXT_CHANGED);
        text_release = (TextReleaseFn)(game + RVA_TEXT_RELEASE);
        node_set_layer = (NodeSetLayerFn)(game + RVA_NODE_SET_LAYER);
        node_set_alpha = (NodeSetAlphaFn)(game + RVA_NODE_SET_ALPHA);
        node_set_color = (NodeSetColorFn)(game + RVA_NODE_SET_COLOR);
        node_set_visible = (NodeSetVisibleFn)(game + RVA_NODE_SET_VISIBLE);
    }
    /* the fold strip: a box and a rectangle of the game's own, and a text node like the label's */
    g_fold_on = g_label_code && hf->code_matches(game + RVA_NODE_INIT, kNodeInitCode);
    if (!g_fold_on)
        hf->log(mod, "the game's %s is not the code this mod knows: no fold strip, the loadout card shows every row",
                g_label_code ? "node init (0x1446840)" : "text code");
    node_init = (NodeInitFn)(game + RVA_NODE_INIT);
    g_frame_on = g_fold_on && hf->code_matches(game + RVA_FRAME_INIT, kFrameInitCode) &&
                 hf->code_matches(game + RVA_FRAME_LAYOUT, kFrameLayoutCode);
    if (g_fold_on && !g_frame_on)
        hf->log(mod, "the game's frame code (0x17909F0, 0x1791380) is not the code this mod knows: the fold strip has "
                "no outline");
    frame_init = (FrameInitFn)(game + RVA_FRAME_INIT);
    frame_layout = (NodeFn)(game + RVA_FRAME_LAYOUT);
    g_eagle_code = 1;
    for (uint32_t i = 0; i < EAGLE_CODE_COUNT && g_eagle_code; i++)
        if (!hf->code_matches(game + kEagleCode[i].rva, kEagleCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: Eagle Rearm reaches only the page shown, "
                    "and pages change during a call-in", kEagleCode[i].name, kEagleCode[i].rva);
            g_eagle_code = 0;
        }
    g_follow_code = g_eagle_code;
    for (uint32_t i = 0; i < HAND_CODE_COUNT && g_follow_code; i++)
        if (!hf->code_matches(game + kHandCode[i].rva, kHandCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: pages can't change while a stratagem is in "
                    "hand or being called in", kHandCode[i].name, kHandCode[i].rva);
            g_follow_code = 0;
        }
    g_ball_code = g_follow_code;
    if (g_ball_code && !hf->code_matches(game + RVA_BALL_ENDED, kBallEndedCode))
    {
        hf->log(mod, "the game's thrown stratagem's end (0x%X) is not the code this mod knows: one that ends without an "
                "activation after a page change marks another row for 2 s", RVA_BALL_ENDED);
        g_ball_code = 0;
    }
    g_park_code = g_label_code && g_eagle_code;
    for (uint32_t i = 0; i < PARK_CODE_COUNT && g_park_code; i++)
        if (!hf->code_matches(game + kParkCode[i].rva, kParkCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: a mission's objective stratagems all stay "
                    "in the list", kParkCode[i].name, kParkCode[i].rva);
            g_park_code = 0;
        }
    if (hf_on_game_thread(mod, Tick, NULL) != 0)
    {
        hf->log(mod, "no game-thread update (HellForge too old?): the page keys do nothing; pages still change for a "
                "stratagem in hand. The hooks go in now");
        InstallHooks(mod);
        return;
    }
    g_ticking = 1;
    hf->log(mod, "the game's code is the one this mod knows; its hooks go in when the game first reaches the ship");
}

/* Taken out of the running game (or replaced): stop the wheel's thread, which the API doesn't know about. */
extern "C" HF_MOD_EXPORT int hellforge_mod_unload(const HfApi* api, HfMod* mod, uint32_t reason)
{
    (void)api; (void)mod; (void)reason;
    StopWheel();
    return 0;
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    if (api->version < 13) return 1; /* code_matches */
    hf = api;
    self = mod;
    LoadSettings();
    ApplySettings(1);
    /* slots = 4: no extra slots, so the loadout screen is left to the game (no hooks there until the count goes above
     * 4, see InstallLoadoutHooks); the pages still take in what other mods add to the list during a mission (P.S.S.),
     * and the guards on the game's limit of 16 still hold */
    if (g_extra == 0) hf->log(mod, "slots = 4: the game's loadout screen; pages only for what other mods add");
    if (api->on(mod, HF_EVENT_GAME_LOADED, GameLoaded, NULL) != 0) return 1; /* on: 0 on success */
    /* other players' cards (RemoteCards) and the host's settings: the mod channel is SDK 16. Whatever the count: a
     * player at 4 may follow a host above it. */
    if (api->size >= offsetof(HfApi, send) + sizeof(void*))
    {
        g_can_send = api->subscribe(mod, HF_ON_MESSAGE, OnMessage, NULL, 0) == 1;
        if (!g_can_send) hf->log(mod, "no messages from the other players: their cards show only their first 4");
    }
    g_can_share = api->size >= offsetof(HfApi, share_get) + sizeof(void*);
    if (!g_can_share) hf->log(mod, "no shared table (HellForge too old?): in co-op each player keeps their own settings");
    AddMenu(api, mod);
    MenuPublish(); /* what the menu shows until the first game update */
    g_started = 1; /* the exports answer from here on */
    return 0;
}
