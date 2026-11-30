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

