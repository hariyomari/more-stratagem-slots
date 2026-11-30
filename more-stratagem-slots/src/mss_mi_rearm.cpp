/* ---- uses that rearm --------------------------------------------------------------------------------------------- */
#include "mss_mi_rearm.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_mi_pages.hpp"
#include "mss_mi_parking.hpp"

namespace mss
{

/* HellForge 0.5's "rearms after uses" (a stats option, its docs/modding/stats-mods.md): a ticked stratagem's uses go
 * with no cooldown between them, the cooldown starts once they are spent, and when it ends they come back. HellForge
 * hooks the cooldown start too (this mod's detour runs first and calls its): spent, it notes the list row, and its
 * update refills that row after the cooldown, but only while the row holds the same type; a row seen with another
 * type is forgotten. A page change puts other entries in the rows, so a stratagem spent on one page would stay at 0
 * uses. So this mod marks its own entries (picks and parked entries) that are spent when their cooldown starts, and
 * its update gives them their uses at ready-up back once the cooldown has ended, in the list or out of it. A row that
 * kept its entry is refilled by HellForge (its update runs before the mods'), and the mark just goes. The game's own
 * entries stay on every page, so their refill is left to HellForge.
 * Only kRvaCooldown marks: every use starts its cooldown there (research/page-change-findings.md) and it is the one
 * HellForge hooks; kRvaCooldownSystems sets a cooldown without a use.
 * The tick is HellForge's StratagemRearm table (SDK 20's hellforge_components.h: a u32 by stratagem type, 1 ticked),
 * read with get_live when the cooldown starts, since it can change while the game runs. A type HellForge refuses the
 * tick on (Eagles, Eagle Rearm, team cooldowns, mods' stratagems) has no row and counts as not ticked. */
constexpr uint32_t kRearmSdk = 20u; /* the first SDK whose loader has the table (an older one logs every read of it) */
static int rearmsAfterUses(uint32_t type)
{
    /* HF_FIELD(StratagemRearm, rearms) spelled out, since SDK 16's hellforge_components.h has no HfStratagemRearm */
    static const HfField rearms = { "StratagemRearm", 25480438u, 0, 4, HF_TYPE_U32, __LINE__ };
    HfLiveValue live;
    if (hf->version < kRearmSdk) return 0;
    return hf->get_live(self, type, &rearms, &live) != 0 && static_cast<uint32_t>(live.now.number) == 1u;
}

/* Each item's row in the list and each parked entry's, or -1. Matched by type in order, as a page change does. */
static void findEntries(const uint8_t* list, uint32_t n, int* found, int* parkRow)
{
    uint8_t taken[kGameListMax] = { 0 };
    for (uint32_t k = 0; k < kMaxItems; k++) found[k] = -1;
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.shown[k] || g_pager.gone[k]) continue;
        uint32_t type = get32(g_pager.state[k]), i = 0;
        while (i < n && (taken[i] || entryType(list, i) != type)) i++;
        if (i == n) continue;
        taken[i] = 1;
        found[k] = static_cast<int>(i);
    }
    findParks(list, n, taken, parkRow);
}

/* Runs after the game started a cooldown on the local list's entry `slot`. */
void rearmMark(uint32_t slot)
{
    const uint8_t* list = localList();
    uint32_t n = list != nullptr ? get32(list + kLoadoutCount) : 0;
    if (list == nullptr || n > kGameListMax || slot >= n) return;
    const uint8_t* e = list + kLoadoutSlots + slot * kLoadoutSlot;
    uint32_t type = get32(e);
    if (get32(e + kEntryUses) != 0 || !rearmsAfterUses(type)) return;
    int found[kMaxItems], parkRow[kGameListMax];
    findEntries(list, n, found, parkRow);
    uint8_t* mark = nullptr;
    const uint8_t* fresh = nullptr;
    for (uint32_t k = 0; k < g_pager.items; k++)
        if (found[k] == static_cast<int>(slot)) { mark = &g_pager.rearm[k]; fresh = g_pager.fresh[k]; }
    for (uint32_t c = 0; c < g_pager.parks; c++)
        if (parkRow[c] == static_cast<int>(slot)) { mark = &g_pager.parkRearm[c]; fresh = g_pager.parkFresh[c]; }
    if (mark == nullptr)
    {
        LOG_ONCE(kLogRearm, "rearm: type %u in row %u is spent and rearms after uses, but its entry is the game's own "
                 "(not a pick or a parked entry): its refill is left to HellForge", type, slot + 1);
        return;
    }
    uint32_t full = get32(fresh + kEntryUses);
    if (*mark || full == 0) return; /* marked by an earlier call for the same use, or nothing to give back */
    *mark = 1;
    LOG_ONCE(kLogRearm, "rearm: type %u in row %u (page %u shown) is spent and rearms after uses: marked, its %u uses "
             "come back when its cooldown ends, in %d ms, wherever it is then", type, slot + 1, g_pager.page + 1, full,
             static_cast<int>((static_cast<int64_t>(get64(e + kEntryCooldownEnd)) -
                               static_cast<int64_t>(clockNow())) / 1000));
}

/* Returns 1 once the entry is done with, 0 while its cooldown runs. A nullptr entry was used up and left the list.
 * `row` (or -1) and `page` (0 for a parked entry) are for the log. */
static int rearmDone(uint8_t* entry, const uint8_t* fresh, int row, uint32_t page, uint64_t now)
{
    uint32_t type = get32(fresh), full = get32(fresh + kEntryUses);
    if (entry == nullptr)
    {
        LOG_ONCE(kLogRearm, "rearm: type %u was used up and left the list before its cooldown ended: not refilled",
                 type);
        return 1;
    }
    uint32_t left = get32(entry + kEntryUses);
    if (left == 0 && now < get64(entry + kEntryCooldownEnd)) return 0;
    char where[48];
    if (row >= 0) wsprintfA(where, page != 0 ? "in row %d" : "a parked entry in row %d", row + 1);
    else if (page != 0) wsprintfA(where, "out of the list, on page %u", page);
    else lstrcpyA(where, "parked, out of the list");
    if (left != 0)
    {
        LOG_ONCE(kLogRearm, "rearm: type %u (%s) has %u uses again, not from this mod (HellForge refills a row that "
                 "kept its entry)", type, where, left);
        return 1;
    }
    put32(entry + kEntryUses, full);
    LOG_ONCE(kLogRearm, "rearm: type %u (%s) refilled now that its cooldown has ended: %u uses", type, where, full);
    return 1;
}

void rearmTick()
{
    if (memchr(g_pager.rearm, 1, sizeof g_pager.rearm) == nullptr &&
        memchr(g_pager.parkRearm, 1, sizeof g_pager.parkRearm) == nullptr) return;
    uint8_t* list = localList();
    uint32_t n = list != nullptr ? get32(list + kLoadoutCount) : 0;
    uint64_t now = clockNow();
    if (list == nullptr || n > kGameListMax || now == 0) return;
    int found[kMaxItems], parkRow[kGameListMax];
    findEntries(list, n, found, parkRow);
    for (uint32_t k = 0; k < g_pager.items; k++)
    {
        if (!g_pager.rearm[k]) continue;
        uint8_t* entry = found[k] >= 0 ? list + kLoadoutSlots + static_cast<uint32_t>(found[k]) * kLoadoutSlot :
                         g_pager.state[k];
        /* used up, as a page change tells it. In a full list its row was written over and its state is its entry */
        if (g_pager.gone[k] || (g_pager.shown[k] && found[k] < 0 && n < kGameListMax)) entry = nullptr;
        if (rearmDone(entry, g_pager.fresh[k], found[k], g_pager.perPage != 0 ? k / g_pager.perPage + 1 : 1, now))
            g_pager.rearm[k] = 0;
    }
    for (uint32_t c = 0; c < g_pager.parks; c++)
    {
        if (!g_pager.parkRearm[c]) continue;
        uint8_t* entry = parkRow[c] >= 0 ? list + kLoadoutSlots + static_cast<uint32_t>(parkRow[c]) * kLoadoutSlot :
                         g_pager.parkState[c];
        if (g_pager.parkGone[c] || parkUsedUp(c, parkRow, n)) entry = nullptr;
        if (rearmDone(entry, g_pager.parkFresh[c], parkRow[c], 0, now)) g_pager.parkRearm[c] = 0;
    }
}

} // namespace mss
