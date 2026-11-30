/* ---- the mouse wheel --------------------------------------------------------------------------------------------- */
#include "mss_mi_wheel.hpp"
#include "mss_state.hpp"
#include "mss_lo_count.hpp"
#include "mod-kit/hmk_input.hpp"

namespace mss
{

/* GetAsyncKeyState has no wheel, and the mod has no way into the game's own input on its update, so a low-level mouse
 * hook on a thread of the mod's own sees the wheel. While the list is open with pages and the game has focus, each
 * notch counts a step for the game update to take, and the wheel message goes no further (a game reading raw input
 * may still see it). "Open" expires by itself (g_wheelUntil, renewed by every game update that sees the list open
 * and, with the label's hook, drawn), so the wheel is never kept from anything else if the game stops updating or the
 * list goes away without closing. */

volatile LONG64 g_wheelUntil; /* GetTickCount64 */
volatile LONG g_wheelSteps;   /* + next, - previous */
static HHOOK g_mouseHook;
HANDLE g_wheelThread;
static DWORD g_wheelThreadId;

/* While the count control is being typed into, every key goes to it and not to the game. A key let go whose press the
 * hook took is taken too, so the game never sees half a key. */
static HHOOK g_keyboardHook;
static LRESULT CALLBACK keyboardHook(int code, WPARAM message, LPARAM data)
{
    static uint8_t taken[256];
    if (code == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
        uint32_t vk = k->vkCode & 0xFFu;
        int down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        int typing = g_ctlEditing && GetTickCount64() - static_cast<ULONGLONG>(g_ctlEditSeen) < 250u &&
                     hmk::gameFocused();
        int passes = vk == VK_LWIN || vk == VK_RWIN || (vk == VK_TAB && (k->flags & LLKHF_ALTDOWN) != 0);
        if (down && typing && !passes)
        {
            taken[vk] = 1;
            AcquireSRWLockExclusive(&g_typedLock);
            if (g_typedHead - g_typedTail < 16) g_typedKeys[g_typedHead++ % 16] = vk;
            ReleaseSRWLockExclusive(&g_typedLock);
            return 1;
        }
        if (!down && taken[vk])
        {
            taken[vk] = 0;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, message, data);
}

static LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM data)
{
    static int rest; /* a high-resolution wheel's part of a notch */
    static int ctlRest;
    if (code == HC_ACTION && message == WM_LBUTTONDOWN && g_ctlEditing) InterlockedExchange(&g_ctlClicked, 1);
    if (code == HC_ACTION && message == WM_MOUSEWHEEL && GetTickCount64() < static_cast<ULONGLONG>(g_ctlWheelUntil) &&
        hmk::gameFocused())
    {
        /* over the loadout card's count control: up adds a slot */
        ctlRest += static_cast<short>(HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(data)->mouseData));
        for (; ctlRest >= WHEEL_DELTA; ctlRest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_ctlWheelSteps, 1);
        for (; ctlRest <= -WHEEL_DELTA; ctlRest += WHEEL_DELTA) InterlockedExchangeAdd(&g_ctlWheelSteps, -1);
        return 1;
    }
    ctlRest = 0;
    if (code == HC_ACTION && message == WM_MOUSEWHEEL)
    {
        if (GetTickCount64() >= static_cast<ULONGLONG>(g_wheelUntil) || !hmk::gameFocused()) rest = 0;
        else
        {
            rest += static_cast<short>(HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(data)->mouseData));
            LONG up = g_wheelInvert ? -1 : 1;
            for (; rest >= WHEEL_DELTA; rest -= WHEEL_DELTA) InterlockedExchangeAdd(&g_wheelSteps, up);
            for (; rest <= -WHEEL_DELTA; rest += WHEEL_DELTA) InterlockedExchangeAdd(&g_wheelSteps, -up);
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, message, data);
}

static DWORD WINAPI wheelThread(void* unused)
{
    (void)unused;
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(reinterpret_cast<void*>(mouseHook)), &module);
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE); /* the thread's message queue, for WM_QUIT */
    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, module, 0);
    g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, module, 0);
    g_keyboardOk = g_keyboardHook != nullptr;
    if (!g_keyboardOk)
        LOG_ONCE(kLogWheel, "no keyboard hook (error %lu): the loadout card's count can't be typed", GetLastError());
    if (g_mouseHook == nullptr)
    {
        LOG_ONCE(kLogWheel, "mouse wheel: no mouse hook (error %lu); the page keys still work", GetLastError());
        return 0;
    }
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    UnhookWindowsHookEx(g_mouseHook);
    g_mouseHook = nullptr;
    if (g_keyboardHook != nullptr) UnhookWindowsHookEx(g_keyboardHook);
    g_keyboardHook = nullptr;
    g_keyboardOk = 0;
    return 0;
}

void startWheel()
{
    if ((!g_wheelOn && !g_loadoutHooked) || g_wheelThread != nullptr) return; /* the count control needs it too */
    g_wheelThread = CreateThread(nullptr, 0, wheelThread, nullptr, 0, &g_wheelThreadId);
    if (g_wheelThread == nullptr)
        hf->log(self, "mouse wheel: no thread (error %lu); the page keys still work", GetLastError());
}

void stopWheel()
{
    InterlockedExchange64(&g_wheelUntil, 0);
    if (g_wheelThread == nullptr) return;
    PostThreadMessageW(g_wheelThreadId, WM_QUIT, 0, 0);
    CloseHandle(g_wheelThread); /* not waited for, the DLL stays loaded and the hook goes when the thread ends */
    g_wheelThread = nullptr;
}

} // namespace mss
