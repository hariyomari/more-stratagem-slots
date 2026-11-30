// ---- uses that rearm ----------------------------------------------------------------------------
#include "mss_mi_rearm.hpp"

#include "mss_game.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"
#include "mss_state.hpp"

using globals::hfApi;
using globals::hfMod;
using globals::pager;

namespace
{

// HellForge 0.5's "rearms after uses" (a stats option, its docs/modding/stats-mods.md): a ticked
// stratagem's uses go with no cooldown between them, the cooldown starts once they are spent, and
// when it ends they come back. HellForge hooks the cooldown start too (this mod's detour runs first
// and calls its): spent, it notes the list row, and its update refills that row after the cooldown,
// but only while the row holds the same type; a row seen with another type is forgotten. A page
// change puts other entries in the rows, so a stratagem spent on one page would stay at 0 uses. So
// this mod marks its own entries (picks and parked entries) that are spent when their cooldown
// starts, and its update gives them their uses at ready-up back once the cooldown has ended, in the
// list or out of it. A row that kept its entry is refilled by HellForge (its update runs before the
// mods'), and the mark just goes. The game's own entries stay on every page, so their refill is
// left to HellForge.
// Only rva::kCooldown marks: every use starts its cooldown there (research/page-change-findings.md)
// and it is the one HellForge hooks; rva::kCooldownSystems sets a cooldown without a use.
// The tick is HellForge's StratagemRearm table (SDK 20's hellforge_components.h: a u32 by stratagem
// type, 1 ticked), read with get_live when the cooldown starts, since it can change while the game
// runs. A type HellForge refuses the tick on (Eagles, Eagle Rearm, team cooldowns, mods'
// stratagems) has no row and counts as not ticked.
// the first SDK whose loader has the table (an older one logs every read of it)
constexpr uint32_t kRearmSdk = 20u;
int rearmsAfterUses(uint32_t type)
{
    // HF_FIELD(StratagemRearm, rearms) spelled out, since SDK 16's hellforge_components.h has no
    // HfStratagemRearm
    static const HfField rearms = {
        .component = "StratagemRearm",
        .layout = 25480438u,
        .offset = 0,
        .size = 4,
        .type = HF_TYPE_U32,
        .line = __LINE__,
    };
    HfLiveValue live;
    if (hfApi->version < kRearmSdk)
        return 0;
    return hfApi->get_live(hfMod, type, &rearms, &live) != 0 &&
           static_cast<uint32_t>(live.now.number) == 1u;
}

// Each item's row in the list and each parked entry's, or -1. Matched by type in order, as a page
// change does.
void findEntries(const uint8_t* list, uint32_t n, int* found, int* parkRow)
{
    uint8_t taken[game::kGameListMax] = {0};
    for (uint32_t k = 0; k < pages::kMaxItems; k++)
        found[k] = -1;
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.shown[k] || pager.gone[k])
            continue;
        uint32_t type = game::get32(pager.state[k]);
        uint32_t i = 0;
        while (i < n && (taken[i] || pages::entryType(list, i) != type))
            i++;
        if (i == n)
            continue;
        taken[i] = 1;
        found[k] = static_cast<int>(i);
    }
    parking::findRows(list, n, taken, parkRow);
}

// Returns 1 once the entry is done with, 0 while its cooldown runs. A nullptr entry was used up and
// left the list. `row` (or -1) and `page` (0 for a parked entry) are for the log.
int rearmDone(uint8_t* entry, const uint8_t* fresh, int row, uint32_t page, uint64_t now)
{
    uint32_t type = game::get32(fresh);
    uint32_t full = game::get32(fresh + game::kEntryUses);
    if (entry == nullptr)
    {
        LOG_ONCE(
            logs::kRearm,
            "rearm: type %u was used up and left the list before its cooldown ended: not refilled",
            type);
        return 1;
    }
    uint32_t left = game::get32(entry + game::kEntryUses);
    if (left == 0 && now < game::get64(entry + game::kEntryCooldownEnd))
        return 0;
    char where[48];
    if (row >= 0)
        wsprintfA(where, page != 0 ? "in row %d" : "a parked entry in row %d", row + 1);
    else if (page != 0)
        wsprintfA(where, "out of the list, on page %u", page);
    else
        lstrcpyA(where, "parked, out of the list");
    if (left != 0)
    {
        LOG_ONCE(
            logs::kRearm,
            "rearm: type %u (%s) has %u uses again, not from this mod (HellForge refills a row that "
            "kept its entry)",
            type,
            where,
            left);
        return 1;
    }
    game::put32(entry + game::kEntryUses, full);
    LOG_ONCE(logs::kRearm,
             "rearm: type %u (%s) refilled now that its cooldown has ended: %u uses",
             type,
             where,
             full);
    return 1;
}

} // namespace

namespace rearm
{

// Runs after the game started a cooldown on the local list's entry `slot`.
void markSpent(uint32_t slot)
{
    const uint8_t* list = pages::localList();
    uint32_t n = list != nullptr ? game::get32(list + game::kLoadoutCount) : 0;
    if (list == nullptr || n > game::kGameListMax || slot >= n)
        return;
    const uint8_t* e = list + game::kLoadoutSlots + slot * game::kLoadoutSlot;
    uint32_t type = game::get32(e);
    if (game::get32(e + game::kEntryUses) != 0 || !rearmsAfterUses(type))
        return;
    int found[pages::kMaxItems];
    int parkRow[game::kGameListMax];
    findEntries(list, n, found, parkRow);
    uint8_t* mark = nullptr;
    const uint8_t* fresh = nullptr;
    for (uint32_t k = 0; k < pager.items; k++)
        if (found[k] == static_cast<int>(slot))
        {
            mark = &pager.rearm[k];
            fresh = pager.fresh[k];
        }
    for (uint32_t c = 0; c < pager.parks; c++)
        if (parkRow[c] == static_cast<int>(slot))
        {
            mark = &pager.parkRearm[c];
            fresh = pager.parkFresh[c];
        }
    if (mark == nullptr)
    {
        LOG_ONCE(
            logs::kRearm,
            "rearm: type %u in row %u is spent and rearms after uses, but its entry is the game's own "
            "(not a pick or a parked entry): its refill is left to HellForge",
            type,
            slot + 1);
        return;
    }
    uint32_t full = game::get32(fresh + game::kEntryUses);
    // marked by an earlier call for the same use, or nothing to give back
    if (*mark || full == 0)
        return;
    *mark = 1;
    LOG_ONCE(
        logs::kRearm,
        "rearm: type %u in row %u (page %u shown) is spent and rearms after uses: marked, its %u uses "
        "come back when its cooldown ends, in %d ms, wherever it is then",
        type,
        slot + 1,
        pager.page + 1,
        full,
        static_cast<int>((static_cast<int64_t>(game::get64(e + game::kEntryCooldownEnd)) -
                          static_cast<int64_t>(game::clockNow())) /
                         1000));
}

void tick()
{
    if (memchr(pager.rearm, 1, sizeof pager.rearm) == nullptr &&
        memchr(pager.parkRearm, 1, sizeof pager.parkRearm) == nullptr)
        return;
    uint8_t* list = pages::localList();
    uint32_t n = list != nullptr ? game::get32(list + game::kLoadoutCount) : 0;
    uint64_t now = game::clockNow();
    if (list == nullptr || n > game::kGameListMax || now == 0)
        return;
    int found[pages::kMaxItems];
    int parkRow[game::kGameListMax];
    findEntries(list, n, found, parkRow);
    for (uint32_t k = 0; k < pager.items; k++)
    {
        if (!pager.rearm[k])
            continue;
        uint8_t* entry = found[k] >= 0 ? list + game::kLoadoutSlots +
                                             static_cast<uint32_t>(found[k]) * game::kLoadoutSlot
                                       : pager.state[k];
        // used up, as a page change tells it. In a full list its row was written over and its state
        // is its entry
        if (pager.gone[k] || (pager.shown[k] && found[k] < 0 && n < game::kGameListMax))
            entry = nullptr;
        if (rearmDone(entry,
                      pager.fresh[k],
                      found[k],
                      pager.perPage != 0 ? k / pager.perPage + 1 : 1,
                      now))
            pager.rearm[k] = 0;
    }
    for (uint32_t c = 0; c < pager.parks; c++)
    {
        if (!pager.parkRearm[c])
            continue;
        uint8_t* entry = parkRow[c] >= 0
                             ? list + game::kLoadoutSlots +
                                   static_cast<uint32_t>(parkRow[c]) * game::kLoadoutSlot
                             : pager.parkState[c];
        if (pager.parkGone[c] || parking::usedUp(c, parkRow, n))
            entry = nullptr;
        if (rearmDone(entry, pager.parkFresh[c], parkRow[c], 0, now))
            pager.parkRearm[c] = 0;
    }
}

} // namespace rearm
