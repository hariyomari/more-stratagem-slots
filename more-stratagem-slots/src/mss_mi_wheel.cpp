// ---- the mouse wheel ----------------------------------------------------------------------------
#include "mss_mi_wheel.hpp"

#include "mod-kit/hmk_input.hpp"
#include "mss_lo_count.hpp"
#include "mss_state.hpp"

using globals::ctlClicked;
using globals::ctlEditing;
using globals::ctlEditSeen;
using globals::ctlWheelSteps;
using globals::ctlWheelUntil;
using globals::hfApi;
using globals::hfMod;
using globals::keyboardOk;
using globals::loadoutHooked;
using globals::typedHead;
using globals::typedKeys;
using globals::typedLock;
using globals::typedTail;
using globals::wheelInvert;
using globals::wheelOn;
using globals::wheelSteps;
using globals::wheelThread;
using globals::wheelUntil;

namespace
{

HHOOK mouseHook;

DWORD wheelThreadId;

// While the count control is being typed into, every key goes to it and not to the game. A key let
// go whose press the hook took is taken too, so the game never sees half a key.
HHOOK keyboardHook;
LRESULT CALLBACK keyboardProc(int code, WPARAM message, LPARAM data)
{
    static uint8_t taken[256];
    if (code == HC_ACTION)
    {
        const KBDLLHOOKSTRUCT* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
        uint32_t vk = k->vkCode & 0xFFu;
        int down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        int typing = ctlEditing && GetTickCount64() - static_cast<ULONGLONG>(ctlEditSeen) < 250u &&
                     hmk::input::gameFocused();
        int passes =
            vk == VK_LWIN || vk == VK_RWIN || (vk == VK_TAB && (k->flags & LLKHF_ALTDOWN) != 0);
        if (down && typing && !passes)
        {
            taken[vk] = 1;
            AcquireSRWLockExclusive(&typedLock);
            if (typedHead - typedTail < 16)
                typedKeys[typedHead++ % 16] = vk;
            ReleaseSRWLockExclusive(&typedLock);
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

LRESULT CALLBACK mouseProc(int code, WPARAM message, LPARAM data)
{
    static int rest; // a high-resolution wheel's part of a notch
    static int ctlRest;
    if (code == HC_ACTION && message == WM_LBUTTONDOWN && ctlEditing)
        InterlockedExchange(&ctlClicked, 1);
    if (code == HC_ACTION && message == WM_MOUSEWHEEL &&
        GetTickCount64() < static_cast<ULONGLONG>(ctlWheelUntil) && hmk::input::gameFocused())
    {
        // over the loadout card's count control: up adds a slot
        ctlRest +=
            static_cast<short>(HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(data)->mouseData));
        for (; ctlRest >= WHEEL_DELTA; ctlRest -= WHEEL_DELTA)
            InterlockedExchangeAdd(&ctlWheelSteps, 1);
        for (; ctlRest <= -WHEEL_DELTA; ctlRest += WHEEL_DELTA)
            InterlockedExchangeAdd(&ctlWheelSteps, -1);
        return 1;
    }
    ctlRest = 0;
    if (code == HC_ACTION && message == WM_MOUSEWHEEL)
    {
        if (GetTickCount64() >= static_cast<ULONGLONG>(wheelUntil) || !hmk::input::gameFocused())
            rest = 0;
        else
        {
            rest += static_cast<short>(
                HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(data)->mouseData));
            LONG up = wheelInvert ? -1 : 1;
            for (; rest >= WHEEL_DELTA; rest -= WHEEL_DELTA)
                InterlockedExchangeAdd(&wheelSteps, up);
            for (; rest <= -WHEEL_DELTA; rest += WHEEL_DELTA)
                InterlockedExchangeAdd(&wheelSteps, -up);
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, message, data);
}

DWORD WINAPI threadProc(void* unused)
{
    (void)unused;
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(reinterpret_cast<void*>(mouseProc)),
                       &module);
    MSG msg;
    // the thread's message queue, for WM_QUIT
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, module, 0);
    keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardProc, module, 0);
    keyboardOk = keyboardHook != nullptr;
    if (!keyboardOk)
        LOG_ONCE(logs::kWheel,
                 "no keyboard hook (error %lu): the loadout card's count can't be typed",
                 GetLastError());
    if (mouseHook == nullptr)
    {
        LOG_ONCE(logs::kWheel,
                 "mouse wheel: no mouse hook (error %lu); the page keys still work",
                 GetLastError());
        return 0;
    }
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        DispatchMessageW(&msg);
    UnhookWindowsHookEx(mouseHook);
    mouseHook = nullptr;
    if (keyboardHook != nullptr)
        UnhookWindowsHookEx(keyboardHook);
    keyboardHook = nullptr;
    keyboardOk = 0;
    return 0;
}

} // namespace

namespace globals
{

// GetAsyncKeyState has no wheel, and the mod has no way into the game's own input on its update, so
// a low-level mouse hook on a thread of the mod's own sees the wheel. While the list is open with
// pages and the game has focus, each notch counts a step for the game update to take, and the wheel
// message goes no further (a game reading raw input may still see it). "Open" expires by itself
// (globals::wheelUntil, renewed by every game update that sees the list open and, with the label's
// hook, drawn), so the wheel is never kept from anything else if the game stops updating or the
// list goes away without closing.

volatile LONG64 wheelUntil; // GetTickCount64
volatile LONG wheelSteps;   // + next, - previous

} // namespace globals

namespace globals
{

HANDLE wheelThread;

} // namespace globals

namespace wheel
{

void start()
{
    // the count control needs it too
    if ((!wheelOn && !loadoutHooked) || wheelThread != nullptr)
        return;
    wheelThread = CreateThread(nullptr, 0, threadProc, nullptr, 0, &wheelThreadId);
    if (wheelThread == nullptr)
        hfApi->log(hfMod,
                   "mouse wheel: no thread (error %lu); the page keys still work",
                   GetLastError());
}

void stop()
{
    InterlockedExchange64(&wheelUntil, 0);
    if (wheelThread == nullptr)
        return;
    PostThreadMessageW(wheelThreadId, WM_QUIT, 0, 0);
    // not waited for, the DLL stays loaded and the hook goes when the thread ends
    CloseHandle(wheelThread);
    wheelThread = nullptr;
}

} // namespace wheel
