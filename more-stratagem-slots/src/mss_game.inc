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

