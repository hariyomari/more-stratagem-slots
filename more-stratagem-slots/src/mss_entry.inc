/* ---- start ------------------------------------------------------------------------------------------------------- */

/* What the game-loaded event found: which optional parts' code matched. Their hooks go in later, with the rest. */
static int g_label_code, g_eagle_code, g_follow_code, g_ball_code, g_park_code;

/* The loadout screen's hooks: with the rest when the count is above 4 then, else the first time it goes above 4 (until
 * then the loadout screen is the game's own). The commit first, so the record keeps its extra slots from the first
 * refresh on. A hook refused part of the way leaves the count at 4 from then on. */
static void InstallLoadoutHooks(HfMod* mod)
{
    static const struct { uint32_t rva; void* detour; void** original; } loadout_hooks[] = {
        { RVA_COMMIT, (void*)Commit, (void**)&g_commit },
        { RVA_BUILD_PANEL, (void*)BuildPanel, (void**)&g_build_panel },
        { RVA_REFRESH, (void*)Refresh, (void**)&g_refresh },
        { RVA_SET_FOCUS, (void*)HookSetFocus, (void**)&g_set_focus },
        { RVA_SET_SLOT, (void*)SetSlot, (void**)&g_set_slot },
        { RVA_PICKER_INPUT, (void*)PickerInput, (void**)&g_picker_input },
        { RVA_CLOSE_PICKER, (void*)ClosePicker, (void**)&g_close_picker },
        { RVA_OPEN_PICKER, (void*)OpenPicker, (void**)&g_open_picker },
        { RVA_HOVER, (void*)Hover, (void**)&g_hover },
        { RVA_NAV, (void*)Nav, (void**)&g_nav },
    };
    if (g_loadout_hooked || !g_loadout_code) return;
    ULONGLONG started = GetTickCount64();
    g_late_hooks = g_hooked; /* after the main hooks: a loadout screen may be up already */
    for (uint32_t i = 0; i < sizeof loadout_hooks / sizeof loadout_hooks[0]; i++)
        if (hf->hook(mod, game + loadout_hooks[i].rva, loadout_hooks[i].detour, loadout_hooks[i].original) != 0)
        {
            hf->log(mod, "a loadout screen hook was refused (the log says why): 4 slots from now on");
            g_loadout_code = 0;
            g_slots = GAME_SLOTS;
            g_extra = 0;
            return;
        }
    g_loadout_hooked = 1;
    if (g_late_hooks && g_ticking) StartWheel(); /* for the count control */
    if (g_late_hooks)
        hf->log(mod, "loadout screen hooks in after %u ms (the count went above 4); a loadout screen up now gets its "
                "extra slots the next time it opens", (unsigned)(GetTickCount64() - started));
}

/* Every hook, in one go. Not in the game-loaded event: HellForge sends that event to the mods one after another on its
 * watch thread, beside the game, and only after the last one moves the game's projectile list to where the projectiles
 * mods added are. Each hook takes 30-90 ms (the game's threads are stopped for it), so this mod's took 0.7-2 s there,
 * and on a slow PC the game reached the title screen first and read an added projectile from the old list (issue #7).
 * None of these is needed before the ship: the loadout screen, ready-up and the mission come after it. */
static void InstallHooks(HfMod* mod)
{
    g_hook_tried = 1;
    ULONGLONG started = GetTickCount64();
    /* The guards on the game's limit of 16 and the pages first, then (with extra slots) the commit, so the record keeps
     * its extra slots from the first refresh on. At slots = 4 only the first: the loadout screen stays the game's. */
    static const struct { uint32_t rva; void* detour; void** original; } hooks[] = {
        { RVA_AUGMENT, (void*)Augment, (void**)&g_augment },
        { RVA_RESET, (void*)Reset, (void**)&g_reset },
        { RVA_LOAD_ASSETS, (void*)LoadAssets, (void**)&g_load_assets },
        { RVA_ACTIVATE, (void*)Activate, (void**)&g_activate },
        { RVA_LIST_OPEN, (void*)ListOpen, (void**)&g_list_open },
        { RVA_COPY_LOADOUT, (void*)CopyLoadout, (void**)&g_copy_loadout },
    };
    for (uint32_t i = 0; i < sizeof hooks / sizeof hooks[0]; i++)
        if (hf->hook(mod, game + hooks[i].rva, hooks[i].detour, hooks[i].original) != 0) return; /* the log says why */
    if (g_extra != 0) InstallLoadoutHooks(mod);
    g_label_ok = g_label_code &&
                 hf->hook(mod, game + RVA_LIST_UPDATE, (void*)ListUpdate, (void**)&g_list_update) == 0;
    int eagles = g_eagle_code;
    if (eagles)
    {
        static const struct { uint32_t rva; void* detour; void** original; } eagle_hooks[] = {
            { RVA_COOLDOWN, (void*)Cooldown, (void**)&g_cooldown },
            { RVA_COOLDOWN_SYSTEMS, (void*)CooldownSystems, (void**)&g_cooldown_systems },
            { RVA_EAGLES_SPENT, (void*)EaglesSpent, (void**)&g_eagles_spent },
            { RVA_EAGLES_USED, (void*)EaglesUsed, (void**)&g_eagles_used },
        };
        for (uint32_t i = 0; i < sizeof eagle_hooks / sizeof eagle_hooks[0] && eagles; i++)
            if (hf->hook(mod, game + eagle_hooks[i].rva, eagle_hooks[i].detour, eagle_hooks[i].original) != 0)
                eagles = 0; /* the log says why; the hooks made stay, and do nothing without g_eagles_ok */
        g_eagles_ok = eagles;
    }
    /* following a stratagem in hand reads the in-hand records the Eagles' code finds, and writes their row */
    g_follow_ok = g_eagles_ok && g_follow_code;
    if (!g_follow_ok && !g_page_lock)
        hf->log(mod, "page_lock = off, but the pages can't follow a stratagem in hand here: they are locked while one is "
                "in hand or being called in");
    int ball = g_follow_ok && g_ball_code &&
               hf->hook(mod, game + RVA_BALL_ENDED, (void*)BallEnded, (void**)&g_ball_ended) == 0; /* the log says why */
    /* parking asks in the label's hook and tells a loadout's stratagems by the Eagles' table */
    g_park_ok = g_label_ok && g_eagles_ok && g_park_code;
    if (g_park_ok) g_available = (AvailableFn)(game + RVA_AVAILABLE);
    if (g_ticking) StartWheel(); /* (page_wheel off: none until it is turned on) */
    g_hooked = 1;
    hf->log(mod, "ready (hooks in after %u ms): %u stratagem slots%s, fold strip %s, page label %s, Eagles across pages "
            "%s, mouse wheel %s, parking %s, pages %s, thrown stratagem's end %s",
            (unsigned)(GetTickCount64() - started), g_slots,
            g_extra == 0 ? " (the game's loadout screen until the count goes above 4; pages for what other mods add)" :
            !g_loadout_hooked ? " (loadout screen hooks refused: the game's)" : "",
            !g_fold_on ? "off" : g_frame_on ? "on" : "on (no outline)",
            g_label_ok ? "on" : "off",
            g_eagles_ok ? "on" : "off", g_wheel_thread != NULL ? "on" : "off", g_park_ok ? "on" : "off",
            Following() ? "follow a stratagem in hand" : "locked while a stratagem is in hand or being called in",
            ball ? "hooked" : "not hooked");
}

/* The game's code is ready: check it, and leave the hooks for the ship (InstallHooks). Only reads here, so HellForge's
 * watch thread moves on at once. */
static void GameLoaded(HfMod* mod, HfEvent event, void* user)
{
    (void)event; (void)user;
    game = hf->module_base("game.dll", NULL);
    if (game == 0) return;
    for (uint32_t i = 0; i < CODE_COUNT; i++)
        if (!hf->code_matches(game + kCode[i].rva, kCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?); nothing changed",
                    kCode[i].name, kCode[i].rva);
            return;
        }
    /* the loadout screen's: checked whatever the count, as it may go above 4 later */
    g_loadout_code = 1;
    for (uint32_t i = 0; i < LOADOUT_CODE_COUNT && g_loadout_code; i++)
        if (!hf->code_matches(game + kLoadoutCode[i].rva, kLoadoutCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows (another game build?): the loadout screen "
                    "stays the game's, with 4 slots; the pages still work", kLoadoutCode[i].name, kLoadoutCode[i].rva);
            g_loadout_code = 0;
        }
    if (g_loadout_code && hf->code_matches(game + RVA_COMMIT_BROADCAST, kCommitBroadcastCode))
        commit_broadcast = (CommitBroadcastFn)(game + RVA_COMMIT_BROADCAST);
    else if (g_loadout_code)
        hf->log(mod, "the game's card commit (0x%X) is not the code this mod knows: a lower count cuts a loadout down at "
                "the player's next pick", RVA_COMMIT_BROADCAST);
    g_code_checked = 1;
    if (!g_loadout_code && g_extra != 0) g_slots = GAME_SLOTS, g_extra = 0; /* (ApplySettings keeps it so) */
    widget_init = (WidgetInitFn)(game + RVA_WIDGET_INIT);
    widget_set_type = (WidgetSetTypeFn)(game + RVA_WIDGET_SET_TYPE);
    node_set_position = (NodeVec2Fn)(game + RVA_NODE_SET_POSITION);
    node_set_pivot = (NodeVec2Fn)(game + RVA_NODE_SET_PIVOT);
    node_set_anchor = (NodeVec2Fn)(game + RVA_NODE_SET_ANCHOR);
    node_add_child = (NodeAddChildFn)(game + RVA_NODE_ADD_CHILD);
    node_set_size = (NodeVec2Fn)(game + RVA_NODE_SET_SIZE);
    special_mode = (SpecialModeFn)(game + RVA_SPECIAL_MODE);
    stable_to_type = (StableToTypeFn)(game + RVA_STABLE_TO_TYPE);
    play_sound = (PlaySoundFn)(game + RVA_PLAY_SOUND);
    input_index = (InputIndexFn)(game + RVA_INPUT_INDEX);
    nav_dir = (NavDirFn)(game + RVA_NAV_DIR);
    cursor_over = (CursorOverFn)(game + RVA_CURSOR_OVER);
    apply_state = (ApplyStateFn)(game + RVA_APPLY_STATE);
    is_hovered = (IsHoveredFn)(game + RVA_IS_HOVERED);

    g_label_code = 1;
    for (uint32_t i = 0; i < LABEL_CODE_COUNT && g_label_code; i++)
        if (!hf->code_matches(game + kLabelCode[i].rva, kLabelCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: no page label (the pages still work)",
                    kLabelCode[i].name, kLabelCode[i].rva);
            g_label_code = 0;
        }
    if (g_label_code)
    {
        text_init = (NodeFn)(game + RVA_TEXT_INIT);
        text_font = (TextFontFn)(game + RVA_TEXT_FONT);
        node_layout = (NodeFn)(game + RVA_NODE_LAYOUT);
        text_changed = (NodeFn)(game + RVA_TEXT_CHANGED);
        text_release = (TextReleaseFn)(game + RVA_TEXT_RELEASE);
        node_set_layer = (NodeSetLayerFn)(game + RVA_NODE_SET_LAYER);
        node_set_alpha = (NodeSetAlphaFn)(game + RVA_NODE_SET_ALPHA);
        node_set_color = (NodeSetColorFn)(game + RVA_NODE_SET_COLOR);
        node_set_visible = (NodeSetVisibleFn)(game + RVA_NODE_SET_VISIBLE);
    }
    /* the fold strip: a box and a rectangle of the game's own, and a text node like the label's */
    g_fold_on = g_label_code && hf->code_matches(game + RVA_NODE_INIT, kNodeInitCode);
    if (!g_fold_on)
        hf->log(mod, "the game's %s is not the code this mod knows: no fold strip, the loadout card shows every row",
                g_label_code ? "node init (0x1446840)" : "text code");
    node_init = (NodeInitFn)(game + RVA_NODE_INIT);
    g_frame_on = g_fold_on && hf->code_matches(game + RVA_FRAME_INIT, kFrameInitCode) &&
                 hf->code_matches(game + RVA_FRAME_LAYOUT, kFrameLayoutCode);
    if (g_fold_on && !g_frame_on)
        hf->log(mod, "the game's frame code (0x17909F0, 0x1791380) is not the code this mod knows: the fold strip has "
                "no outline");
    frame_init = (FrameInitFn)(game + RVA_FRAME_INIT);
    frame_layout = (NodeFn)(game + RVA_FRAME_LAYOUT);
    g_eagle_code = 1;
    for (uint32_t i = 0; i < EAGLE_CODE_COUNT && g_eagle_code; i++)
        if (!hf->code_matches(game + kEagleCode[i].rva, kEagleCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: Eagle Rearm reaches only the page shown, "
                    "and pages change during a call-in", kEagleCode[i].name, kEagleCode[i].rva);
            g_eagle_code = 0;
        }
    g_follow_code = g_eagle_code;
    for (uint32_t i = 0; i < HAND_CODE_COUNT && g_follow_code; i++)
        if (!hf->code_matches(game + kHandCode[i].rva, kHandCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: pages can't change while a stratagem is in "
                    "hand or being called in", kHandCode[i].name, kHandCode[i].rva);
            g_follow_code = 0;
        }
    g_ball_code = g_follow_code;
    if (g_ball_code && !hf->code_matches(game + RVA_BALL_ENDED, kBallEndedCode))
    {
        hf->log(mod, "the game's thrown stratagem's end (0x%X) is not the code this mod knows: one that ends without an "
                "activation after a page change marks another row for 2 s", RVA_BALL_ENDED);
        g_ball_code = 0;
    }
    g_park_code = g_label_code && g_eagle_code;
    for (uint32_t i = 0; i < PARK_CODE_COUNT && g_park_code; i++)
        if (!hf->code_matches(game + kParkCode[i].rva, kParkCode[i].pattern))
        {
            hf->log(mod, "the game's %s (0x%X) is not the code this mod knows: a mission's objective stratagems all stay "
                    "in the list", kParkCode[i].name, kParkCode[i].rva);
            g_park_code = 0;
        }
    if (hf_on_game_thread(mod, Tick, NULL) != 0)
    {
        hf->log(mod, "no game-thread update (HellForge too old?): the page keys do nothing; pages still change for a "
                "stratagem in hand. The hooks go in now");
        InstallHooks(mod);
        return;
    }
    g_ticking = 1;
    hf->log(mod, "the game's code is the one this mod knows; its hooks go in when the game first reaches the ship");
}

/* Taken out of the running game (or replaced): stop the wheel's thread, which the API doesn't know about. */
extern "C" HF_MOD_EXPORT int hellforge_mod_unload(const HfApi* api, HfMod* mod, uint32_t reason)
{
    (void)api; (void)mod; (void)reason;
    StopWheel();
    return 0;
}

HF_MOD_EXPORT int hellforge_mod_init(const HfApi* api, HfMod* mod)
{
    if (api->version < 13) return 1; /* code_matches */
    hf = api;
    self = mod;
    LoadSettings();
    ApplySettings(1);
    /* slots = 4: no extra slots, so the loadout screen is left to the game (no hooks there until the count goes above
     * 4, see InstallLoadoutHooks); the pages still take in what other mods add to the list during a mission (P.S.S.),
     * and the guards on the game's limit of 16 still hold */
    if (g_extra == 0) hf->log(mod, "slots = 4: the game's loadout screen; pages only for what other mods add");
    if (api->on(mod, HF_EVENT_GAME_LOADED, GameLoaded, NULL) != 0) return 1; /* on: 0 on success */
    /* other players' cards (RemoteCards) and the host's settings: the mod channel is SDK 16. Whatever the count: a
     * player at 4 may follow a host above it. */
    if (api->size >= offsetof(HfApi, send) + sizeof(void*))
    {
        g_can_send = api->subscribe(mod, HF_ON_MESSAGE, OnMessage, NULL, 0) == 1;
        if (!g_can_send) hf->log(mod, "no messages from the other players: their cards show only their first 4");
    }
    g_can_share = api->size >= offsetof(HfApi, share_get) + sizeof(void*);
    if (!g_can_share) hf->log(mod, "no shared table (HellForge too old?): in co-op each player keeps their own settings");
    AddMenu(api, mod);
    MenuPublish(); /* what the menu shows until the first game update */
    g_started = 1; /* the exports answer from here on */
    return 0;
}
