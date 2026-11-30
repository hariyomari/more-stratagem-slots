/* ---- the host's settings ----------------------------------------------------------------------------------------- */
#include "mss_host.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_settings.hpp"

namespace mss
{

/* In co-op the host's slots and page_lock are everyone's. The host puts its own in a row of the mod's shared table
 * (SDK 16, where HellForge gives a late joiner every row). A joined player uses the row while it is there, and it never
 * changes their own settings. */
constexpr uint64_t kHostRowKey = 0x5453484D5353ull; /* "MSSHST" */
constexpr uint32_t kHostMagic = 0x3148534Du;        /* "MSH1" */
constexpr uint32_t kShareRetryMs = 5000u;
typedef struct { uint32_t magic, slots, page_lock; } HostRow;
int g_canShare; /* this HellForge has the shared table and the session's role */
int g_hostOn;   /* joined with the host's row there, so its settings are in force */
uint32_t g_hostSlots;
int g_hostLock;
uint32_t g_role = HF_SESSION_SOLO;

void syncHost(void)
{
    if (!g_canShare) return;
    HfSession session;
    memset(&session, 0, sizeof session);
    hf->session(self, &session);
    static HostRow shared; /* the row this machine set as host, for this session version */
    static uint32_t version = 0xFFFFFFFFu;
    static ULONGLONG refusedAt;
    if (session.version != version || session.role != g_role)
    {
        if (session.role != g_role)
            LOG_ONCE(kLogSettings, "co-op: %s", session.role == HF_SESSION_HOST ? "hosting; this machine's slots and "
                     "page_lock are everyone's" : session.role == HF_SESSION_JOINER ? "joined; the host's slots and "
                     "page_lock apply" : "solo; this machine's own settings apply");
        version = session.version;
        g_role = session.role;
        memset(&shared, 0, sizeof shared);
        refusedAt = 0;
    }
    int on = 0;
    if (g_role == HF_SESSION_HOST)
    {
        HostRow row = { kHostMagic, g_own.slots, g_own.page_lock };
        ULONGLONG ms = GetTickCount64();
        if (memcmp(&row, &shared, sizeof row) != 0 && (refusedAt == 0 || ms - refusedAt >= kShareRetryMs))
        {
            if (hf->share_set(self, kHostRowKey, &row, sizeof row) == 0)
            {
                shared = row;
                refusedAt = 0;
                LOG_ONCE(kLogSettings, "co-op: shared slots = %u, page_lock %s with the lobby", row.slots,
                         row.page_lock ? "on" : "off");
            }
            else
            {
                refusedAt = ms; /* the loader's log says why */
                LOG_ONCE(kLogSettings, "co-op: the shared table refused this machine's settings; tried again in %u s",
                         kShareRetryMs / 1000);
            }
        }
    }
    else if (g_role == HF_SESSION_JOINER)
    {
        HostRow row;
        memset(&row, 0, sizeof row);
        if (hf->share_get(self, kHostRowKey, &row, sizeof row) == sizeof row && row.magic == kHostMagic)
        {
            on = 1;
            uint32_t slots = clamp(row.slots, kGameSlots, kMaxSlots);
            if (!g_hostOn || slots != g_hostSlots || (row.page_lock != 0) != g_hostLock)
                LOG_ONCE(kLogSettings, "co-op: the host's settings: slots = %u, page_lock %s", slots,
                         row.page_lock ? "on" : "off");
            g_hostSlots = slots;
            g_hostLock = row.page_lock != 0;
        }
    }
    if (g_hostOn && !on) LOG_ONCE(kLogSettings, "co-op: no host's settings now; this machine's own apply");
    g_hostOn = on;
}

} // namespace mss
