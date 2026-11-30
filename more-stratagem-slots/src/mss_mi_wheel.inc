/* ---- the mouse wheel --------------------------------------------------------------------------------------------- */

/* GetAsyncKeyState has no wheel, and the mod has no way into the game's own input on its update, so a low-level mouse
 * hook on a thread of the mod's own sees the wheel. While the list is open with pages and the game has focus, each
 * notch (120) counts a step, up = next page (the previous with page_wheel_invert), and the wheel message goes no
 * further (best effort: a game reading raw input may still see it). The game update takes the steps. "Open" expires by itself (g_wheel_until, renewed by
 * every game update that sees the list open and, with the label's hook, drawn), so the wheel is never kept from
 * anything else if the game stops updating or the list goes away without closing. */
#define WHEEL_LIVE_MS 250u
static volatile LONG64 g_wheel_until; /* GetTickCount64 */
static volatile LONG g_wheel_steps;   /* + next, - previous */
static HHOOK g_mouse_hook;
static HANDLE g_wheel_thread;
static DWORD g_wheel_thread_id;

/* While the count control is being typed into (and its card updated in the last 250 ms, with the game in front): every
 * key goes to it and not to the game. A key let go whose press the hook took is taken too, so the game never sees half
 * a key. The Windows keys and Alt+Tab go through. */
static HHOOK g_keyboard_hook;
static LRESULT CALLBACK KeyboardHook(int code, WPARAM message, LPARAM data)
{
    static uint8_t taken[256];
    if (code == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)data;
        uint32_t vk = k->vkCode & 0xFFu;
        int down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        int typing = g_ctl_editing && GetTickCount64() - (ULONGLONG)g_ctl_edit_seen < 250u && GameFocused();
        int passes = vk == VK_LWIN || vk == VK_RWIN || (vk == VK_TAB && (k->flags & LLKHF_ALTDOWN) != 0);
        if (down && typing && !passes)
        {
            taken[vk] = 1;
            AcquireSRWLockExclusive(&g_typed_lock);
            if (g_typed_head - g_typed_tail < 16) g_typed_keys[g_typed_head++ % 16] = vk;
            ReleaseSRWLockExclusive(&g_typed_lock);
            return 1;
        }
        if (!down && taken[vk])
        {
            taken[vk] = 0;
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, message, data);
}

static LRESULT CALLBACK MouseHook(int code, WPARAM message, LPARAM data)
{
    static int rest; /* a high-resolution wheel's part of a notch */
    static int ctl_rest;
    if (code == HC_ACTION && message == WM_LBUTTONDOWN && g_ctl_editing) InterlockedExchange(&g_ctl_clicked, 1);
    if (code == HC_ACTION && message == WM_MOUSEWHEEL && GetTickCount64() < (ULONGLONG)g_ctl_wheel_until &&
        GameFocused())
    {
        /* over the loadout card's count control: up adds a slot */
        ctl_rest += (short)HIWORD(((const MSLLHOOKSTRUCT*)data)->mouseData);
        for (; ctl_rest >= WHEEL_DELTA; ctl_rest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_ctl_wheel_steps, 1);
        for (; ctl_rest <= -WHEEL_DELTA; ctl_rest += WHEEL_DELTA) InterlockedExchangeAdd(&g_ctl_wheel_steps, -1);
        return 1;
    }
    ctl_rest = 0;
    if (code == HC_ACTION && message == WM_MOUSEWHEEL)
    {
        if (GetTickCount64() >= (ULONGLONG)g_wheel_until || !GameFocused()) rest = 0;
        else
        {
            rest += (short)HIWORD(((const MSLLHOOKSTRUCT*)data)->mouseData);
            LONG up = g_wheel_invert ? -1 : 1;
            for (; rest >= WHEEL_DELTA; rest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_wheel_steps, up);
            for (; rest <= -WHEEL_DELTA; rest += WHEEL_DELTA) InterlockedExchangeAdd(&g_wheel_steps, -up);
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, message, data);
}

static DWORD WINAPI WheelThread(void* unused)
{
    (void)unused;
    HMODULE module = NULL;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCWSTR)(void*)MouseHook, &module);
    MSG msg;
    PeekMessageW(&msg, NULL, WM_USER, WM_USER, PM_NOREMOVE); /* the thread's message queue, for WM_QUIT */
    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, module, 0);
    g_keyboard_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHook, module, 0);
    g_keyboard_ok = g_keyboard_hook != NULL;
    if (!g_keyboard_ok)
        LOG_ONCE(LOG_WHEEL, "no keyboard hook (error %lu): the loadout card's count can't be typed", GetLastError());
    if (g_mouse_hook == NULL)
    {
        LOG_ONCE(LOG_WHEEL, "mouse wheel: no mouse hook (error %lu); the page keys still work", GetLastError());
        return 0;
    }
    while (GetMessageW(&msg, NULL, 0, 0) > 0) DispatchMessageW(&msg);
    UnhookWindowsHookEx(g_mouse_hook);
    g_mouse_hook = NULL;
    if (g_keyboard_hook != NULL) UnhookWindowsHookEx(g_keyboard_hook);
    g_keyboard_hook = NULL;
    g_keyboard_ok = 0;
    return 0;
}

static void StartWheel(void)
{
    if ((!g_wheel_on && !g_loadout_hooked) || g_wheel_thread != NULL) return; /* (the count control takes it too) */
    g_wheel_thread = CreateThread(NULL, 0, WheelThread, NULL, 0, &g_wheel_thread_id);
    if (g_wheel_thread == NULL) hf->log(self, "mouse wheel: no thread (error %lu); the page keys still work", GetLastError());
}

static void StopWheel(void)
{
    InterlockedExchange64(&g_wheel_until, 0);
    if (g_wheel_thread == NULL) return;
    PostThreadMessageW(g_wheel_thread_id, WM_QUIT, 0, 0);
    CloseHandle(g_wheel_thread); /* not waited for: the DLL stays loaded, and the hook goes when the thread ends */
    g_wheel_thread = NULL;
}

