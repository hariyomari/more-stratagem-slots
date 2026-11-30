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

