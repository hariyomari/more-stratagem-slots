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

