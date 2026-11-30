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

