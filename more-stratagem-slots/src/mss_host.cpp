// ---- the host's settings ------------------------------------------------------------------------
#include "mss_host.hpp"

#include "mss_game.hpp"
#include "mss_settings.hpp"
#include "mss_state.hpp"

using globals::canShare;
using globals::hfApi;
using globals::hfMod;
using globals::hostLock;
using globals::hostOn;
using globals::hostSlots;
using globals::own;
using globals::role;

namespace
{

// In co-op the host's slots and page_lock are everyone's. The host puts its own in a row of the
// mod's shared table (SDK 16, where HellForge gives a late joiner every row). A joined player uses
// the row while it is there, and it never changes their own settings.
constexpr uint64_t kHostRowKey = 0x5453484D5353ull; // "MSSHST"
constexpr uint32_t kHostMagic = 0x3148534Du;        // "MSH1"
constexpr uint32_t kShareRetryMs = 5000u;
struct HostRow
{
    uint32_t magic;
    uint32_t slots;
    uint32_t page_lock;
};

} // namespace

namespace globals
{

int canShare; // this HellForge has the shared table and the session's role
int hostOn;   // joined with the host's row there, so its settings are in force
uint32_t hostSlots;
int hostLock;
uint32_t role = HF_SESSION_SOLO;

} // namespace globals

namespace host
{

void sync()
{
    if (!canShare)
        return;
    HfSession session;
    memset(&session, 0, sizeof session);
    hfApi->session(hfMod, &session);
    static HostRow shared; // the row this machine set as host, for this session version
    static uint32_t version = 0xFFFFFFFFu;
    static ULONGLONG refusedAt;
    if (session.version != version || session.role != role)
    {
        if (session.role != role)
            LOG_ONCE(logs::kSettings,
                     "co-op: %s",
                     session.role == HF_SESSION_HOST ? "hosting; this machine's slots and "
                                                       "page_lock are everyone's"
                     : session.role == HF_SESSION_JOINER
                         ? "joined; the host's slots and "
                           "page_lock apply"
                         : "solo; this machine's own settings apply");
        version = session.version;
        role = session.role;
        memset(&shared, 0, sizeof shared);
        refusedAt = 0;
    }
    int on = 0;
    if (role == HF_SESSION_HOST)
    {
        HostRow row = {
            .magic = kHostMagic,
            .slots = own.slots,
            .page_lock = own.pageLock,
        };
        ULONGLONG ms = GetTickCount64();
        if (memcmp(&row, &shared, sizeof row) != 0 &&
            (refusedAt == 0 || ms - refusedAt >= kShareRetryMs))
        {
            if (hfApi->share_set(hfMod, kHostRowKey, &row, sizeof row) == 0)
            {
                shared = row;
                refusedAt = 0;
                LOG_ONCE(logs::kSettings,
                         "co-op: shared slots = %u, page_lock %s with the lobby",
                         row.slots,
                         row.page_lock ? "on" : "off");
            }
            else
            {
                refusedAt = ms; // the loader's log says why
                LOG_ONCE(
                    logs::kSettings,
                    "co-op: the shared table refused this machine's settings; tried again in %u s",
                    kShareRetryMs / 1000);
            }
        }
    }
    else if (role == HF_SESSION_JOINER)
    {
        HostRow row;
        memset(&row, 0, sizeof row);
        if (hfApi->share_get(hfMod, kHostRowKey, &row, sizeof row) == sizeof row &&
            row.magic == kHostMagic)
        {
            on = 1;
            uint32_t slots = settings::clamp(row.slots, game::kGameSlots, game::kMaxSlots);
            if (!hostOn || slots != hostSlots || (row.page_lock != 0) != hostLock)
                LOG_ONCE(logs::kSettings,
                         "co-op: the host's settings: slots = %u, page_lock %s",
                         slots,
                         row.page_lock ? "on" : "off");
            hostSlots = slots;
            hostLock = row.page_lock != 0;
        }
    }
    if (hostOn && !on)
        LOG_ONCE(logs::kSettings, "co-op: no host's settings now; this machine's own apply");
    hostOn = on;
}

} // namespace host
