// ---- start --------------------------------------------------------------------------------------
#include "mss_entry.hpp"

#include "mss_apply.hpp"
#include "mss_exports.hpp"
#include "mss_game.hpp"
#include "mss_game_code.hpp"
#include "mss_host.hpp"
#include "mss_lo_hooks.hpp"
#include "mss_lo_remote.hpp"
#include "mss_menu.hpp"
#include "mss_mi_eagles.hpp"
#include "mss_mi_hand.hpp"
#include "mss_mi_label.hpp"
#include "mss_mi_wheel.hpp"
#include "mss_settings.hpp"
#include "mss_state.hpp"
#include "mss_tick.hpp"

using game::ApplyStateFn;
using game::AvailableFn;
using game::CommitBroadcastFn;
using game::CursorOverFn;
using game::FrameInitFn;
using game::InputIndexFn;
using game::IsHoveredFn;
using game::NavDirFn;
using game::NodeAddChildFn;
using game::NodeFn;
using game::NodeInitFn;
using game::NodeSetAlphaFn;
using game::NodeSetColorFn;
using game::NodeSetLayerFn;
using game::NodeSetVisibleFn;
using game::NodeVec2Fn;
using game::PlaySoundFn;
using game::SpecialModeFn;
using game::StableToTypeFn;
using game::TextFontFn;
using game::TextReleaseFn;
using game::WidgetInitFn;
using game::WidgetSetTypeFn;
using globals::canSend;
using globals::canShare;
using globals::codeChecked;
using globals::codeState;
using globals::eaglesOk;
using globals::extra;
using globals::foldOn;
using globals::followOk;
using globals::frameOn;
using globals::hfApi;
using globals::hfGame;
using globals::hfMod;
using globals::hooked;
using globals::hookTried;
using globals::labelOk;
using globals::lateHooks;
using globals::loadoutCode;
using globals::loadoutHooked;
using globals::pageLock;
using globals::parkOk;
using globals::slots;
using globals::started;
using globals::ticking;
using globals::wheelThread;

namespace
{

// Which optional parts' code matched at the game-loaded event. Their hooks go in later, with the
// rest.
int labelCode;
int eagleCode;
int followCode;
int ballCode;
int parkCode;

// Checks the game's code and leaves the hooks for the ship (installHooks). Only reads here, so
// HellForge's watch thread moves on at once. True when the code is the one this mod knows and
// entry::gameTick is there to put the hooks in.
bool checkCode(HfMod* mod)
{
    hfGame = hfApi->module_base("game.dll", nullptr);
    if (hfGame == 0)
        return false;
    for (uint32_t i = 0; i < game::kCodeCount; i++)
        if (!hfApi->code_matches(hfGame + game::kCode[i].rva, game::kCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows (another game build?); nothing changed",
                game::kCode[i].name,
                game::kCode[i].rva);
            return false;
        }
    // the loadout screen's code is checked whatever the count, as it may go above 4 later
    loadoutCode = 1;
    for (uint32_t i = 0; i < game::kLoadoutCodeCount && loadoutCode; i++)
        if (!hfApi->code_matches(hfGame + game::kLoadoutCode[i].rva, game::kLoadoutCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows (another game build?): the loadout screen "
                "stays the game's, with 4 slots; the pages still work",
                game::kLoadoutCode[i].name,
                game::kLoadoutCode[i].rva);
            loadoutCode = 0;
        }
    if (loadoutCode &&
        hfApi->code_matches(hfGame + rva::kCommitBroadcast, game::kCommitBroadcastCode))
        game::commitBroadcast = reinterpret_cast<CommitBroadcastFn>(hfGame + rva::kCommitBroadcast);
    else if (loadoutCode)
        hfApi->log(
            mod,
            "the game's card commit (0x%X) is not the code this mod knows: a lower count cuts a loadout down at "
            "the player's next pick",
            rva::kCommitBroadcast);
    codeChecked = 1;
    // settings::enforce keeps it so
    if (!loadoutCode && extra != 0)
        slots = game::kGameSlots, extra = 0;
    game::widgetInit = reinterpret_cast<WidgetInitFn>(hfGame + rva::kWidgetInit);
    game::widgetSetType = reinterpret_cast<WidgetSetTypeFn>(hfGame + rva::kWidgetSetType);
    game::nodeSetPosition = reinterpret_cast<NodeVec2Fn>(hfGame + rva::kNodeSetPosition);
    game::nodeSetPivot = reinterpret_cast<NodeVec2Fn>(hfGame + rva::kNodeSetPivot);
    game::nodeSetAnchor = reinterpret_cast<NodeVec2Fn>(hfGame + rva::kNodeSetAnchor);
    game::nodeAddChild = reinterpret_cast<NodeAddChildFn>(hfGame + rva::kNodeAddChild);
    game::nodeSetSize = reinterpret_cast<NodeVec2Fn>(hfGame + rva::kNodeSetSize);
    game::specialMode = reinterpret_cast<SpecialModeFn>(hfGame + rva::kSpecialMode);
    game::stableToType = reinterpret_cast<StableToTypeFn>(hfGame + rva::kStableToType);
    game::playSound = reinterpret_cast<PlaySoundFn>(hfGame + rva::kPlaySound);
    game::inputIndex = reinterpret_cast<InputIndexFn>(hfGame + rva::kInputIndex);
    game::navDir = reinterpret_cast<NavDirFn>(hfGame + rva::kNavDir);
    game::cursorOver = reinterpret_cast<CursorOverFn>(hfGame + rva::kCursorOver);
    game::applyState = reinterpret_cast<ApplyStateFn>(hfGame + rva::kApplyState);
    game::isHovered = reinterpret_cast<IsHoveredFn>(hfGame + rva::kIsHovered);

    labelCode = 1;
    for (uint32_t i = 0; i < game::kLabelCodeCount && labelCode; i++)
        if (!hfApi->code_matches(hfGame + game::kLabelCode[i].rva, game::kLabelCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows: no page label (the pages still work)",
                game::kLabelCode[i].name,
                game::kLabelCode[i].rva);
            labelCode = 0;
        }
    if (labelCode)
    {
        game::textInit = reinterpret_cast<NodeFn>(hfGame + rva::kTextInit);
        game::textFont = reinterpret_cast<TextFontFn>(hfGame + rva::kTextFont);
        game::nodeLayout = reinterpret_cast<NodeFn>(hfGame + rva::kNodeLayout);
        game::textChanged = reinterpret_cast<NodeFn>(hfGame + rva::kTextChanged);
        game::textRelease = reinterpret_cast<TextReleaseFn>(hfGame + rva::kTextRelease);
        game::nodeSetLayer = reinterpret_cast<NodeSetLayerFn>(hfGame + rva::kNodeSetLayer);
        game::nodeSetAlpha = reinterpret_cast<NodeSetAlphaFn>(hfGame + rva::kNodeSetAlpha);
        game::nodeSetColor = reinterpret_cast<NodeSetColorFn>(hfGame + rva::kNodeSetColor);
        game::nodeSetVisible = reinterpret_cast<NodeSetVisibleFn>(hfGame + rva::kNodeSetVisible);
    }
    // the fold strip is a box and a rectangle of the game's own, and a text node like the label's
    foldOn = labelCode && hfApi->code_matches(hfGame + rva::kNodeInit, game::kNodeInitCode);
    if (!foldOn)
        hfApi->log(
            mod,
            "the game's %s is not the code this mod knows: no fold strip, the loadout card shows every row",
            labelCode ? "node init (0x1446840)" : "text code");
    game::nodeInit = reinterpret_cast<NodeInitFn>(hfGame + rva::kNodeInit);
    frameOn = foldOn && hfApi->code_matches(hfGame + rva::kFrameInit, game::kFrameInitCode) &&
              hfApi->code_matches(hfGame + rva::kFrameLayout, game::kFrameLayoutCode);
    if (foldOn && !frameOn)
        hfApi->log(
            mod,
            "the game's frame code (0x17909F0, 0x1791380) is not the code this mod knows: the fold strip has "
            "no outline");
    game::frameInit = reinterpret_cast<FrameInitFn>(hfGame + rva::kFrameInit);
    game::frameLayout = reinterpret_cast<NodeFn>(hfGame + rva::kFrameLayout);
    eagleCode = 1;
    for (uint32_t i = 0; i < game::kEagleCodeCount && eagleCode; i++)
        if (!hfApi->code_matches(hfGame + game::kEagleCode[i].rva, game::kEagleCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows: Eagle Rearm reaches only the page shown, "
                "and pages change during a call-in",
                game::kEagleCode[i].name,
                game::kEagleCode[i].rva);
            eagleCode = 0;
        }
    followCode = eagleCode;
    for (uint32_t i = 0; i < game::kHandCodeCount && followCode; i++)
        if (!hfApi->code_matches(hfGame + game::kHandCode[i].rva, game::kHandCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows: pages can't change while a stratagem is in "
                "hand or being called in",
                game::kHandCode[i].name,
                game::kHandCode[i].rva);
            followCode = 0;
        }
    ballCode = followCode;
    if (ballCode && !hfApi->code_matches(hfGame + rva::kBallEnded, game::kBallEndedCode))
    {
        hfApi->log(
            mod,
            "the game's thrown stratagem's end (0x%X) is not the code this mod knows: one that ends without an "
            "activation after a page change marks another row for 2 s",
            rva::kBallEnded);
        ballCode = 0;
    }
    parkCode = labelCode && eagleCode;
    for (uint32_t i = 0; i < game::kParkCodeCount && parkCode; i++)
        if (!hfApi->code_matches(hfGame + game::kParkCode[i].rva, game::kParkCode[i].pattern))
        {
            hfApi->log(
                mod,
                "the game's %s (0x%X) is not the code this mod knows: a mission's objective stratagems all stay "
                "in the list",
                game::kParkCode[i].name,
                game::kParkCode[i].rva);
            parkCode = 0;
        }
    if (!ticking)
    {
        hfApi->log(
            mod,
            "no game-thread update (HellForge too old?): the page keys do nothing; pages still change for a "
            "stratagem in hand. The hooks go in now");
        entry::installHooks(mod);
        return false;
    }
    hfApi->log(
        mod,
        "the game's code is the one this mod knows; its hooks go in when the game first reaches the ship");
    return true;
}

void gameLoaded(HfMod* mod, HfEvent event, void* user)
{
    (void)event;
    (void)user;
    // stored last, so entry::gameTick starts with every check done
    InterlockedExchange(&codeState, checkCode(mod) ? entry::kCodeKnown : entry::kCodeOther);
}

} // namespace

namespace entry
{

// The loadout screen's hooks go in with the rest when the count is above 4, else the first time it
// goes above 4. The commit goes first, so the record keeps its extra slots from the first refresh
// on.
void installLoadoutHooks(HfMod* mod)
{
    static const struct
    {
        uint32_t rva;
        void* detour;
        void** original;
    } loadoutHooks[] = {
        {
            .rva = rva::kCommit,
            .detour = reinterpret_cast<void*>(loadout::commitHook),
            .original = reinterpret_cast<void**>(&original::commit),
        },
        {
            .rva = rva::kBuildPanel,
            .detour = reinterpret_cast<void*>(loadout::buildPanelHook),
            .original = reinterpret_cast<void**>(&original::buildPanel),
        },
        {
            .rva = rva::kRefresh,
            .detour = reinterpret_cast<void*>(loadout::refreshHook),
            .original = reinterpret_cast<void**>(&original::refresh),
        },
        {
            .rva = rva::kSetFocus,
            .detour = reinterpret_cast<void*>(loadout::setFocusHook),
            .original = reinterpret_cast<void**>(&original::setFocus),
        },
        {
            .rva = rva::kSetSlot,
            .detour = reinterpret_cast<void*>(loadout::setSlotHook),
            .original = reinterpret_cast<void**>(&original::setSlot),
        },
        {
            .rva = rva::kPickerInput,
            .detour = reinterpret_cast<void*>(loadout::pickerInputHook),
            .original = reinterpret_cast<void**>(&original::pickerInput),
        },
        {
            .rva = rva::kClosePicker,
            .detour = reinterpret_cast<void*>(loadout::closePickerHook),
            .original = reinterpret_cast<void**>(&original::closePicker),
        },
        {
            .rva = rva::kOpenPicker,
            .detour = reinterpret_cast<void*>(loadout::openPickerHook),
            .original = reinterpret_cast<void**>(&original::openPicker),
        },
        {
            .rva = rva::kHover,
            .detour = reinterpret_cast<void*>(loadout::hoverHook),
            .original = reinterpret_cast<void**>(&original::hover),
        },
        {
            .rva = rva::kNav,
            .detour = reinterpret_cast<void*>(loadout::navHook),
            .original = reinterpret_cast<void**>(&original::nav),
        },
    };
    if (loadoutHooked || !loadoutCode)
        return;
    ULONGLONG started = GetTickCount64();
    lateHooks = hooked; // after the main hooks a loadout screen may be up already
    for (uint32_t i = 0; i < sizeof loadoutHooks / sizeof loadoutHooks[0]; i++)
        if (hfApi->hook(mod,
                        hfGame + loadoutHooks[i].rva,
                        loadoutHooks[i].detour,
                        loadoutHooks[i].original) != 0)
        {
            hfApi->log(mod,
                       "a loadout screen hook was refused (the log says why): 4 slots from now on");
            loadoutCode = 0;
            slots = game::kGameSlots;
            extra = 0;
            return;
        }
    loadoutHooked = 1;
    if (lateHooks && ticking)
        wheel::start(); // for the count control
    if (lateHooks)
        hfApi->log(
            mod,
            "loadout screen hooks in after %u ms (the count went above 4); a loadout screen up now gets its "
            "extra slots the next time it opens",
            static_cast<unsigned>(GetTickCount64() - started));
}

// Every hook, in one go. Not in the game-loaded event: HellForge sends that event to the mods one
// after another on its watch thread, beside the game, and only after the last one moves the game's
// projectile list to where the projectiles mods added are. Each hook takes 30-90 ms (the game's
// threads are stopped for it), so this mod's took 0.7-2 s there, and on a slow PC the game reached
// the title screen first and read an added projectile from the old list (issue #7). None of these
// is needed before the ship: the loadout screen, ready-up and the mission come after it.
void installHooks(HfMod* mod)
{
    hookTried = 1;
    ULONGLONG started = GetTickCount64();
    // The guards on the game's limit of 16 and the pages first, then, with extra slots, the loadout
    // screen's.
    static const struct
    {
        uint32_t rva;
        void* detour;
        void** original;
    } hooks[] = {
        {
            .rva = rva::kAugment,
            .detour = reinterpret_cast<void*>(pages::augmentHook),
            .original = reinterpret_cast<void**>(&original::augment),
        },
        {
            .rva = rva::kReset,
            .detour = reinterpret_cast<void*>(pages::resetHook),
            .original = reinterpret_cast<void**>(&original::reset),
        },
        {
            .rva = rva::kLoadAssets,
            .detour = reinterpret_cast<void*>(pages::loadAssetsHook),
            .original = reinterpret_cast<void**>(&original::loadAssets),
        },
        {
            .rva = rva::kActivate,
            .detour = reinterpret_cast<void*>(hand::activateHook),
            .original = reinterpret_cast<void**>(&original::activate),
        },
        {
            .rva = rva::kListOpen,
            .detour = reinterpret_cast<void*>(pages::listOpenHook),
            .original = reinterpret_cast<void**>(&original::listOpen),
        },
        {
            .rva = rva::kCopyLoadout,
            .detour = reinterpret_cast<void*>(pages::copyLoadoutHook),
            .original = reinterpret_cast<void**>(&original::copyLoadout),
        },
    };
    for (uint32_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        // the log says why
        if (hfApi->hook(mod, hfGame + hooks[i].rva, hooks[i].detour, hooks[i].original) != 0)
            return;
    if (extra != 0)
        installLoadoutHooks(mod);
    labelOk = labelCode && hfApi->hook(mod,
                                       hfGame + rva::kListUpdate,
                                       reinterpret_cast<void*>(label::listUpdateHook),
                                       reinterpret_cast<void**>(&original::listUpdate)) == 0;
    int eagles = eagleCode;
    if (eagles)
    {
        static const struct
        {
            uint32_t rva;
            void* detour;
            void** original;
        } eagleHooks[] = {
            {
                .rva = rva::kCooldown,
                .detour = reinterpret_cast<void*>(eagles::cooldownHook),
                .original = reinterpret_cast<void**>(&original::cooldown),
            },
            {
                .rva = rva::kCooldownSystems,
                .detour = reinterpret_cast<void*>(eagles::cooldownSystemsHook),
                .original = reinterpret_cast<void**>(&original::cooldownSystems),
            },
            {
                .rva = rva::kEaglesSpent,
                .detour = reinterpret_cast<void*>(eagles::eaglesSpentHook),
                .original = reinterpret_cast<void**>(&original::eaglesSpent),
            },
            {
                .rva = rva::kEaglesUsed,
                .detour = reinterpret_cast<void*>(eagles::eaglesUsedHook),
                .original = reinterpret_cast<void**>(&original::eaglesUsed),
            },
        };
        for (uint32_t i = 0; i < sizeof eagleHooks / sizeof eagleHooks[0] && eagles; i++)
            if (hfApi->hook(mod,
                            hfGame + eagleHooks[i].rva,
                            eagleHooks[i].detour,
                            eagleHooks[i].original) != 0)
                eagles = 0; // the hooks already made stay, and do nothing without globals::eaglesOk
        eaglesOk = eagles;
    }
    // following a stratagem in hand reads the in-hand records the Eagles' code finds, and writes
    // their row
    followOk = eaglesOk && followCode;
    if (!followOk && !pageLock)
        hfApi->log(
            mod,
            "page_lock = off, but the pages can't follow a stratagem in hand here: they are locked while one is "
            "in hand or being called in");
    int ball = followOk && ballCode &&
               hfApi->hook(mod,
                           hfGame + rva::kBallEnded,
                           reinterpret_cast<void*>(hand::ballEndedHook),
                           reinterpret_cast<void**>(&original::ballEnded)) == 0;
    // parking asks in the label's hook and tells a loadout's stratagems by the Eagles' table
    parkOk = labelOk && eaglesOk && parkCode;
    if (parkOk)
        game::available = reinterpret_cast<AvailableFn>(hfGame + rva::kAvailable);
    if (ticking)
        wheel::start(); // with page_wheel off there is no thread until it is turned on
    hooked = 1;
    hfApi->log(
        mod,
        "ready (hooks in after %u ms): %u stratagem slots%s, fold strip %s, page label %s, Eagles across pages "
        "%s, mouse wheel %s, parking %s, pages %s, thrown stratagem's end %s",
        static_cast<unsigned>(GetTickCount64() - started),
        slots,
        extra == 0
            ? " (the game's loadout screen until the count goes above 4; pages for what other mods add)"
        : !loadoutHooked ? " (loadout screen hooks refused: the game's)"
                         : "",
        !foldOn   ? "off"
        : frameOn ? "on"
                  : "on (no outline)",
        labelOk ? "on" : "off",
        eaglesOk ? "on" : "off",
        wheelThread != nullptr ? "on" : "off",
        parkOk ? "on" : "off",
        hand::following() ? "follow a stratagem in hand"
                          : "locked while a stratagem is in hand or being called in",
        ball ? "hooked" : "not hooked");
}

} // namespace entry

// The mod is taken out of the running game or replaced. Stops the wheel's thread, which the API
// doesn't know about, and gives the settings menu to another mod.
extern "C" HF_MOD_EXPORT int hellforge_mod_unload(const HfApi* api, HfMod* mod, uint32_t reason)
{
    (void)api;
    (void)mod;
    (void)reason;
    wheel::stop();
    hmk::stop();
    return 0;
}

extern "C" HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    hmk::start(api, mod);
    if (api->version < 13)
        return 1; // code_matches needs 13
    hfApi = api;
    hfMod = mod;
    settings::load();
    settings::enforce(1);
    if (extra == 0)
        hfApi->log(mod, "slots = 4: the game's loadout screen; pages only for what other mods add");
    // other players' cards (remote::sync) and the host's settings need the mod channel, which is
    // SDK 16. Done whatever the count, as a player at 4 may follow a host above it.
    if (HMK_HAS(send))
    {
        canSend = api->subscribe(mod, HF_ON_MESSAGE, remote::onMessage, nullptr, 0) == 1;
        if (!canSend)
            hfApi->log(mod,
                       "no messages from the other players: their cards show only their first 4");
    }
    canShare = HMK_HAS(share_get);
    if (!canShare)
        hfApi->log(
            mod,
            "no shared table (HellForge too old?): in co-op each player keeps their own settings");
    menu::add();
    menu::publish(); // what the menu shows until the first game update
    // Last, as HellForge calls gameLoaded from inside `on` when the game is loaded already, and
    // entry::gameTick does its work once gameLoaded has ended.
    ticking = hmk::onTick(entry::gameTick);
    if (api->on(mod, HF_EVENT_GAME_LOADED, gameLoaded, nullptr) != 0)
    {
        hmk::stop(); // the page goes out of the settings menu again
        return 1;
    }
    started = 1; // the exports answer from here on
    return 0;
}
