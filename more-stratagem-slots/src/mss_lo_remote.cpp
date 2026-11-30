// ---- other players' cards -----------------------------------------------------------------------
#include "mss_lo_remote.hpp"

#include "mss_game.hpp"
#include "mss_lo_focus.hpp"
#include "mss_lo_widgets.hpp"
#include "mss_mi_pages.hpp"
#include "mss_state.hpp"

using globals::canSend;
using globals::hfApi;
using globals::hfMod;
using panels::Panel;

namespace
{

// The game sends a player's loadout to the others with its first 4 stratagems only, so another
// player's card would show its extra slots empty. Each machine sends its own picks 5 and up through
// HellForge's mod channel (SDK 16), when they change and every kRemoteResendMs while another
// player's card is shown, so a late joiner gets them too. Only the display changes, the records
// stay as the game wrote them.

constexpr uint32_t kRemoteMagic = 0x3153534Du; // "MSS1": a message of picks 5 and up
constexpr uint32_t kRemoteMax = 8u;            // players remembered
constexpr uint32_t kRemoteResendMs = 2000u;
// keep sending this long after another player's card was shown
constexpr uint32_t kRemoteSeenMs = 3000u;
struct RemoteMessage
{
    uint32_t magic;
    uint32_t count;
    uint32_t types[game::kMaxExtra];
};
struct Remote
{
    uint64_t peer;
    uint32_t count;
    uint32_t types[game::kMaxExtra];
};
Remote remotes[kRemoteMax];
uint32_t remoteCount;
uint32_t remoteNext;
uint32_t remoteSerial; // messages taken in, a card refills when it hasn't seen the latest

const Remote* findRemote(uint64_t peer)
{
    if (peer == 0)
        return nullptr;
    for (uint32_t i = 0; i < remoteCount; i++)
        if (remotes[i].peer == peer)
            return &remotes[i];
    return nullptr;
}

} // namespace

namespace globals
{

int canSend; // this HellForge has the mod channel

} // namespace globals

namespace remote
{

void onMessage(HfMod* mod, const HfEventInfo* event, void* user)
{
    (void)mod;
    (void)user;
    if (event->kind != HF_ON_MESSAGE || event->size < sizeof(HfMessageEvent))
        return;
    const HfMessageEvent* m = reinterpret_cast<const HfMessageEvent*>(event);
    RemoteMessage in;
    if (m->bytes < 8 || m->bytes > sizeof in)
        return;
    memset(&in, 0, sizeof in);
    memcpy(&in, m->data, m->bytes);
    if (in.magic != kRemoteMagic || in.count > game::kMaxExtra || m->bytes != 8 + in.count * 4)
    {
        LOG_ONCE(logs::kRemote,
                 "a message from player %llx that is not this mod's picks (%u bytes): left out",
                 static_cast<unsigned long long>(m->from),
                 m->bytes);
        return;
    }
    Remote* r = const_cast<Remote*>(findRemote(m->from));
    if (r == nullptr)
    {
        if (remoteCount < kRemoteMax)
            r = &remotes[remoteCount++];
        else
            r = &remotes[remoteNext], remoteNext = (remoteNext + 1) % kRemoteMax;
        r->peer = m->from;
        r->count = 0xFFFFFFFFu;
    }
    if (r->count == in.count && memcmp(r->types, in.types, in.count * 4) == 0)
        return; // a resend
    char list[game::kMaxExtra * 12] = "";
    for (uint32_t k = 0; k < in.count; k++)
    {
        char one[12];
        wsprintfA(one, " %u", in.types[k]);
        lstrcatA(list, one);
    }
    LOG_ONCE(logs::kRemote,
             "player %llx sent picks 5 and up: %u of them,%s",
             static_cast<unsigned long long>(m->from),
             in.count,
             in.count ? list : " none");
    r->count = in.count;
    memset(r->types, 0, sizeof r->types);
    memcpy(r->types, in.types, in.count * 4);
    remoteSerial++;
}

void fillExtras(Panel* p, const uint8_t* loadout)
{
    uint32_t index[game::kMaxExtra];
    uint32_t count = 0;
    uint32_t found = 0;
    if (loadout != nullptr)
        found = panels::extraEntries(loadout, index, &count, p->extra);
    // Another player's card shows what they sent, whatever the record holds. The game syncs their
    // record with their first 4 only, or, to a player who joins later, with the first 16 (so 12
    // extra: the rest would stay empty).
    const Remote* r = findRemote(recordPeer(loadout));
    if (r != nullptr)
        found = 0;
    for (uint32_t k = 0; k < game::kMaxExtra; k++) // past the count stays empty
    {
        uint32_t type =
            k >= p->extra ? 0
            : k < found ? game::get32(loadout + game::kLoadoutSlots + index[k] * game::kLoadoutSlot)
            : r != nullptr && k < r->count ? r->types[k]
                                           : 0;
        if (game::get32(panels::extraWidget(p, k) + game::kWidgetType) != type)
            game::widgetSetType(panels::extraWidget(p, k), type);
    }
    p->remoteSeen = remoteSerial;
    if (found != 0)
        LOG_ONCE(logs::kRefresh,
                 "refresh panel %p: record %p holds %u, %u in the extra slots",
                 static_cast<void*>(p->panel),
                 static_cast<const void*>(loadout),
                 count,
                 found);
    else if (r != nullptr)
        LOG_ONCE(
            logs::kRemote,
            "panel %p shows player %llx: the record holds %u, the extra slots take the %u that player sent",
            static_cast<void*>(p->panel),
            static_cast<unsigned long long>(r->peer),
            count,
            r->count < p->extra ? r->count : p->extra);
}

// Runs every frame from each card's hover test. Sends the local card's picks when they changed or
// are due again, and refills another player's card when a message came in since it last filled.
void sync(Panel* p)
{
    const uint8_t* loadout = reinterpret_cast<const uint8_t*>(
        static_cast<uintptr_t>(game::get64(p->panel + game::kPanelShown)));
    uint64_t peer = recordPeer(loadout);
    uint64_t local = game::localPeer();
    if (peer == 0 || local == 0)
        return;
    ULONGLONG ms = GetTickCount64();
    static ULONGLONG othersSeen;
    static ULONGLONG lastSent;
    static RemoteMessage sent = {
        .magic = 0,
        .count = 0xFFFFFFFFu,
        .types = {0},
    };
    if (peer != local)
    {
        othersSeen = ms;
        static uint64_t logged[kRemoteMax];
        int known = 0;
        for (uint32_t i = 0; i < kRemoteMax && !known; i++)
            known = logged[i] == peer;
        for (uint32_t i = 0; i < kRemoteMax && !known; i++)
            if (logged[i] == 0)
            {
                logged[i] = peer, known = 1;
                LOG_ONCE(logs::kRemote,
                         "panel %p is player %llx's card: its record %p holds %u",
                         static_cast<void*>(p->panel),
                         static_cast<unsigned long long>(peer),
                         static_cast<const void*>(loadout),
                         game::get32(loadout + game::kLoadoutCount));
            }
        if (p->remoteSeen != remoteSerial)
            fillExtras(p, loadout);
        return;
    }
    if (!canSend || ms - othersSeen > kRemoteSeenMs)
        return;
    RemoteMessage out = {
        .magic = kRemoteMagic,
        .count = 0,
        .types = {0},
    };
    for (uint32_t k = 0; k < p->extra; k++)
    {
        const uint8_t* w = panels::extraWidget(p, k);
        out.types[k] = focus::isLocked(w) ? 0 : game::get32(w + game::kWidgetType);
        if (out.types[k] != 0)
            out.count = k + 1;
    }
    int changed = out.count != sent.count || memcmp(out.types, sent.types, out.count * 4) != 0;
    if (!changed && ms - lastSent < kRemoteResendMs)
        return;
    lastSent = ms;
    // refused (the log says why), tried again
    if (hfApi->send(hfMod, HF_TO_ALL, &out, 8 + out.count * 4) != 0)
        return;
    if (changed)
        LOG_ONCE(logs::kRemote,
                 "sent this card's picks 5 and up to the other players: %u of them",
                 out.count);
    sent = out;
}

} // namespace remote
