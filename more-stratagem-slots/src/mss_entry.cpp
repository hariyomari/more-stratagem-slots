/* ---- start ------------------------------------------------------------------------------------------------------- */
#include "mss_entry.hpp"
#include "mss_game.hpp"
#include "mss_state.hpp"
#include "mss_lo_remote.hpp"
#include "mss_lo_hooks.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_eagles.hpp"
#include "mss_mi_label.hpp"
#include "mss_mi_wheel.hpp"
#include "mss_exports.hpp"
#include "mss_tick.hpp"
#include "mss_settings.hpp"
#include "mss_host.hpp"
#include "mss_apply.hpp"
#include "mss_menu.hpp"

namespace mss
{

/* Which optional parts' code matched at the game-loaded event. Their hooks go in later, with the rest. */
static int g_labelCode, g_eagleCode, g_followCode, g_ballCode, g_parkCode;

/* The loadout screen's hooks go in with the rest when the count is above 4, else the first time it goes above 4. The
 * commit goes first, so the record keeps its extra slots from the first refresh on. */
void installLoadoutHooks(HfMod* mod)
{
    static const struct { uint32_t rva; void* detour; void** original; } loadoutHooks[] = {
        { kRvaCommit, reinterpret_cast<void*>(commitHook), reinterpret_cast<void**>(&g_commit) },
        { kRvaBuildPanel, reinterpret_cast<void*>(buildPanelHook), reinterpret_cast<void**>(&g_buildPanel) },
        { kRvaRefresh, reinterpret_cast<void*>(refreshHook), reinterpret_cast<void**>(&g_refresh) },
        { kRvaSetFocus, reinterpret_cast<void*>(setFocusHook), reinterpret_cast<void**>(&g_setFocus) },
        { kRvaSetSlot, reinterpret_cast<void*>(setSlotHook), reinterpret_cast<void**>(&g_setSlot) },
        { kRvaPickerInput, reinterpret_cast<void*>(pickerInputHook), reinterpret_cast<void**>(&g_pickerInput) },
        { kRvaClosePicker, reinterpret_cast<void*>(closePickerHook), reinterpret_cast<void**>(&g_closePicker) },
        { kRvaOpenPicker, reinterpret_cast<void*>(openPickerHook), reinterpret_cast<void**>(&g_openPicker) },
        { kRvaHover, reinterpret_cast<void*>(hoverHook), reinterpret_cast<void**>(&g_hover) },
        { kRvaNav, reinterpret_cast<void*>(navHook), reinterpret_cast<void**>(&g_nav) },
    };
    if (g_loadoutHooked || !g_loadoutCode) return;
    ULONGLONG started = GetTickCount64();
    g_lateHooks = g_hooked; /* after the main hooks a loadout screen may be up already */
    for (uint32_t i = 0; i < sizeof loadoutHooks / sizeof loadoutHooks[0]; i++)
        if (hf->hook(mod, game + loadoutHooks[i].rva, loadoutHooks[i].detour, loadoutHooks[i].original) != 0)
        {
            hf->log(mod, "a loadout screen hook was refused (the log says why): 4 slots from now on");
            g_loadoutCode = 0;
            g_slots = kGameSlots;
            g_extra = 0;
            return;
        }
    g_loadoutHooked = 1;
    if (g_lateHooks && g_ticking) startWheel(); /* for the count control */
    if (g_lateHooks)
        hf->log(mod, "loadout screen hooks in after %u ms (the count went above 4); a loadout screen up now gets its "
                "extra slots the next time it opens", static_cast<unsigned>(GetTickCount64() - started));
}

/* Every hook, in one go. Not in the game-loaded event: HellForge sends that event to the mods one after another on its
 * watch thread, beside the game, and only after the last one moves the game's projectile list to where the projectiles
 * mods added are. Each hook takes 30-90 ms (the game's threads are stopped for it), so this mod's took 0.7-2 s there,
 * and on a slow PC the game reached the title screen first and read an added projectile from the old list (issue #7).
 * None of these is needed before the ship: the loadout screen, ready-up and the mission come after it. */
void installHooks(HfMod* mod)
{
    g_hookTried = 1;
    ULONGLONG started = GetTickCount64();
    /* The guards on the game's limit of 16 and the pages first, then, with extra slots, the loadout screen's. */
    static const struct { uint32_t rva; void* detour; void** original; } hooks[] = {
        { kRvaAugment, reinterpret_cast<void*>(augmentHook), reinterpret_cast<void**>(&g_augment) },
        { kRvaReset, reinterpret_cast<void*>(resetHook), reinterpret_cast<void**>(&g_reset) },
        { kRvaLoadAssets, reinterpret_cast<void*>(loadAssetsHook), reinterpret_cast<void**>(&g_loadAssets) },
        { kRvaActivate, reinterpret_cast<void*>(activateHook), reinterpret_cast<void**>(&g_activate) },
        { kRvaListOpen, reinterpret_cast<void*>(listOpenHook), reinterpret_cast<void**>(&g_listOpen) },
        { kRvaCopyLoadout, reinterpret_cast<void*>(copyLoadoutHook), reinterpret_cast<void**>(&g_copyLoadout) },
    };
    for (uint32_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (hf->hook(mod, game + hooks[i].rva, hooks[i].detour, hooks[i].original) != 0) return; /* the log says why */
    if (g_extra != 0) installLoadoutHooks(mod);
    g_labelOk = g_labelCode &&
                 hf->hook(mod, game + kRvaListUpdate, reinterpret_cast<void*>(listUpdateHook),
                          reinterpret_cast<void**>(&g_listUpdate)) == 0;
    int eagles = g_eagleCode;
    if (eagles)
    {
        static const struct { uint32_t rva; void* detour; void** original; } eagleHooks[] = {
            { kRvaCooldown, reinterpret_cast<void*>(cooldownHook), reinterpret_cast<void**>(&g_cooldown) },
            { kRvaCooldownSystems, reinterpret_cast<void*>(cooldownSystemsHook),
              reinterpret_cast<void**>(&g_cooldownSystems) },
            { kRvaEaglesSpent, reinterpret_cast<void*>(eaglesSpentHook), reinterpret_cast<void**>(&g_eaglesSpent) },
            { kRvaEaglesUsed, reinterpret_cast<void*>(eaglesUsedHook), reinterpret_cast<void**>(&g_eaglesUsed) },
        };
        for (uint32_t i = 0; i < sizeof eagleHooks / sizeof eagleHooks[0] && eagles; i++)
            if (hf->hook(mod, game + eagleHooks[i].rva, eagleHooks[i].detour, eagleHooks[i].original) != 0)
                eagles = 0; /* the hooks already made stay, and do nothing without g_eaglesOk */
        g_eaglesOk = eagles;
    }
    /* following a stratagem in hand reads the in-hand records the Eagles' code finds, and writes their row */
    g_followOk = g_eaglesOk && g_followCode;
    if (!g_followOk && !g_pageLock)
        hf->log(mod, "page_lock = off, but the pages can't follow a stratagem in hand here: they are locked while one is "
                "in hand or being called in");
    int ball = g_followOk && g_ballCode &&
               hf->hook(mod, game + kRvaBallEnded, reinterpret_cast<void*>(ballEndedHook),
                        reinterpret_cast<void**>(&g_ballEnded)) == 0;
    /* parking asks in the label's hook and tells a loadout's stratagems by the Eagles' table */
    g_parkOk = g_labelOk && g_eaglesOk && g_parkCode;
    if (g_parkOk) g_available = reinterpret_cast<AvailableFn>(game + kRvaAvailable);
    if (g_ticking) startWheel(); /* with page_wheel off there is no thread until it is turned on */
    g_hooked = 1;
    hf->log(mod, "ready (hooks in after %u ms): %u stratagem slots%s, fold strip %s, page label %s, Eagles across pages "
            "%s, mouse wheel %s, parking %s, pages %s, thrown stratagem's end %s",
            static_cast<unsigned>(GetTickCount64() - started), g_slots,
            g_extra == 0 ? " (the game's loadout screen until the count goes above 4; pages for what other mods add)" :
            !g_loadoutHooked ? " (loadout screen hooks refused: the game's)" : "",
            !g_foldOn ? "off" : g_frameOn ? "on" : "on (no outline)",
            g_labelOk ? "on" : "off",
            g_eaglesOk ? "on" : "off", g_wheelThread != nullptr ? "on" : "off", g_parkOk ? "on" : "off",
            following() ? "follow a stratagem in hand" : "locked while a stratagem is in hand or being called in",
            ball ? "hooked" : "not hooked");
}

/* Checks the game's code and leaves the hooks for the ship (installHooks). Only reads here, so HellForge's watch thread
 * moves on at once. */
static void gameLoaded(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    game = hf->module_base("game.dll", nullptr);
    if (game == 0) return;
    for (uint32_t i = 0; i < kCodeCount; i++)
        if (!hf->code_matches(game + kCode[i].rva, kCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?); nothing changed",
                    kCode[i].name, kCode[i].rva);
            return;
        }
    /* the loadout screen's code is checked whatever the count, as it may go above 4 later */
    g_loadoutCode = 1;
    for (uint32_t i = 0; i < kLoadoutCodeCount && g_loadoutCode; i++)
        if (!hf->code_matches(game + kLoadoutCode[i].rva, kLoadoutCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?): the loadout screen "
                    "stays the game's, with 4 slots; the pages still work", kLoadoutCode[i].name, kLoadoutCode[i].rva);
            g_loadoutCode = 0;
        }
    if (g_loadoutCode && hf->code_matches(game + kRvaCommitBroadcast, kCommitBroadcastCode))
        commitBroadcast = reinterpret_cast<CommitBroadcastFn>(game + kRvaCommitBroadcast);
    else if (g_loadoutCode)
        hf->log(mod, "the game's card commit (0x%X) is not the code this mod knows: a lower count cuts a loadout down at "
                "the player's next pick", kRvaCommitBroadcast);
    g_codeChecked = 1;
    if (!g_loadoutCode && g_extra != 0) g_slots = kGameSlots, g_extra = 0; /* applySettings keeps it so */
    widgetInit = reinterpret_cast<WidgetInitFn>(game + kRvaWidgetInit);
    widgetSetType = reinterpret_cast<WidgetSetTypeFn>(game + kRvaWidgetSetType);
    nodeSetPosition = reinterpret_cast<NodeVec2Fn>(game + kRvaNodeSetPosition);
    nodeSetPivot = reinterpret_cast<NodeVec2Fn>(game + kRvaNodeSetPivot);
    nodeSetAnchor = reinterpret_cast<NodeVec2Fn>(game + kRvaNodeSetAnchor);
    nodeAddChild = reinterpret_cast<NodeAddChildFn>(game + kRvaNodeAddChild);
    nodeSetSize = reinterpret_cast<NodeVec2Fn>(game + kRvaNodeSetSize);
    specialMode = reinterpret_cast<SpecialModeFn>(game + kRvaSpecialMode);
    stableToType = reinterpret_cast<StableToTypeFn>(game + kRvaStableToType);
    playSound = reinterpret_cast<PlaySoundFn>(game + kRvaPlaySound);
    inputIndex = reinterpret_cast<InputIndexFn>(game + kRvaInputIndex);
    navDir = reinterpret_cast<NavDirFn>(game + kRvaNavDir);
    cursorOver = reinterpret_cast<CursorOverFn>(game + kRvaCursorOver);
    applyState = reinterpret_cast<ApplyStateFn>(game + kRvaApplyState);
    isHovered = reinterpret_cast<IsHoveredFn>(game + kRvaIsHovered);

    g_labelCode = 1;
    for (uint32_t i = 0; i < kLabelCodeCount && g_labelCode; i++)
        if (!hf->code_matches(game + kLabelCode[i].rva, kLabelCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: no page label (the pages still work)",
                    kLabelCode[i].name, kLabelCode[i].rva);
            g_labelCode = 0;
        }
    if (g_labelCode)
    {
        textInit = reinterpret_cast<NodeFn>(game + kRvaTextInit);
        textFont = reinterpret_cast<TextFontFn>(game + kRvaTextFont);
        nodeLayout = reinterpret_cast<NodeFn>(game + kRvaNodeLayout);
        textChanged = reinterpret_cast<NodeFn>(game + kRvaTextChanged);
        textRelease = reinterpret_cast<TextReleaseFn>(game + kRvaTextRelease);
        nodeSetLayer = reinterpret_cast<NodeSetLayerFn>(game + kRvaNodeSetLayer);
        nodeSetAlpha = reinterpret_cast<NodeSetAlphaFn>(game + kRvaNodeSetAlpha);
        nodeSetColor = reinterpret_cast<NodeSetColorFn>(game + kRvaNodeSetColor);
        nodeSetVisible = reinterpret_cast<NodeSetVisibleFn>(game + kRvaNodeSetVisible);
    }
    /* the fold strip is a box and a rectangle of the game's own, and a text node like the label's */
    g_foldOn = g_labelCode && hf->code_matches(game + kRvaNodeInit, kNodeInitCode);
    if (!g_foldOn)
        hf->log(mod, "the game's %s is not the code this mod knows: no fold strip, the loadout card shows every row",
                g_labelCode ? "node init (0x1446840)" : "text code");
    nodeInit = reinterpret_cast<NodeInitFn>(game + kRvaNodeInit);
    g_frameOn = g_foldOn && hf->code_matches(game + kRvaFrameInit, kFrameInitCode) &&
                 hf->code_matches(game + kRvaFrameLayout, kFrameLayoutCode);
    if (g_foldOn && !g_frameOn)
        hf->log(mod, "the game's frame code (0x17909F0, 0x1791380) is not the code this mod knows: the fold strip has "
                "no outline");
    frameInit = reinterpret_cast<FrameInitFn>(game + kRvaFrameInit);
    frameLayout = reinterpret_cast<NodeFn>(game + kRvaFrameLayout);
    g_eagleCode = 1;
    for (uint32_t i = 0; i < kEagleCodeCount && g_eagleCode; i++)
        if (!hf->code_matches(game + kEagleCode[i].rva, kEagleCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: Eagle Rearm reaches only the page shown, "
                    "and pages change during a call-in", kEagleCode[i].name, kEagleCode[i].rva);
            g_eagleCode = 0;
        }
    g_followCode = g_eagleCode;
    for (uint32_t i = 0; i < kHandCodeCount && g_followCode; i++)
        if (!hf->code_matches(game + kHandCode[i].rva, kHandCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: pages can't change while a stratagem is in "
                    "hand or being called in", kHandCode[i].name, kHandCode[i].rva);
            g_followCode = 0;
        }
    g_ballCode = g_followCode;
    if (g_ballCode && !hf->code_matches(game + kRvaBallEnded, kBallEndedCode))
    {
        hf->log(mod, "the game's thrown stratagem's end (0x%X) is not the code this mod knows: one that ends without an "
                "activation after a page change marks another row for 2 s", kRvaBallEnded);
        g_ballCode = 0;
    }
    g_parkCode = g_labelCode && g_eagleCode;
    for (uint32_t i = 0; i < kParkCodeCount && g_parkCode; i++)
        if (!hf->code_matches(game + kParkCode[i].rva, kParkCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: a mission's objective stratagems all stay "
                    "in the list", kParkCode[i].name, kParkCode[i].rva);
            g_parkCode = 0;
        }
    if (hf_on_game_thread(mod, gameTick, nullptr) != 0)
    {
        hf->log(mod, "no game-thread update (HellForge too old?): the page keys do nothing; pages still change for a "
                "stratagem in hand. The hooks go in now");
        installHooks(mod);
        return;
    }
    g_ticking = 1;
    hf->log(mod, "the game's code is the one this mod knows; its hooks go in when the game first reaches the ship");
}

/* The mod is taken out of the running game or replaced. Stops the wheel's thread, which the API doesn't know about. */
extern "C" HF_MOD_EXPORT int hellforge_mod_unload(const HfApi* api, HfMod* mod, uint32_t reason)
{
    (void)api; (void)mod; (void)reason;
    stopWheel();
    return 0;
}

extern "C" HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    if (api->version < 13) return 1; /* code_matches needs 13 */
    hf = api;
    self = mod;
    loadSettings();
    applySettings(1);
    if (g_extra == 0) hf->log(mod, "slots = 4: the game's loadout screen; pages only for what other mods add");
    if (api->on(mod, HF_EVENT_GAME_LOADED, gameLoaded, nullptr) != 0) return 1; /* on: 0 on success */
    /* other players' cards (remoteCards) and the host's settings need the mod channel, which is SDK 16. Done whatever
     * the count, as a player at 4 may follow a host above it. */
    if (api->size >= offsetof(HfApi, send) + sizeof(void*))
    {
        g_canSend = api->subscribe(mod, HF_ON_MESSAGE, onMessage, nullptr, 0) == 1;
        if (!g_canSend) hf->log(mod, "no messages from the other players: their cards show only their first 4");
    }
    g_canShare = api->size >= offsetof(HfApi, share_get) + sizeof(void*);
    if (!g_canShare) hf->log(mod, "no shared table (HellForge too old?): in co-op each player keeps their own settings");
    addMenu(api, mod);
    menuPublish(); /* what the menu shows until the first game update */
    g_started = 1; /* the exports answer from here on */
    return 0;
}

} // namespace mss
