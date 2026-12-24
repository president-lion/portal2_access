#include "input.h"
#include "captions.h"
#include "log.h"
#include "menu.h"
#include "modmenu.h"
#include "nav.h"
#include "markers.h"
#include "objective.h"
#include "sonar.h"
#include "speech.h"
#include <windows.h>

namespace p2a {

namespace {

HWND g_hwnd = nullptr;
WNDPROC g_prev = nullptr;
bool g_unicode = false;
int g_depth = 0;
bool g_swallowChar = false;
double g_lastCheck = 0;

BOOL CALLBACK FindGameWindow(HWND h, LPARAM out)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char cls[64];
    if (GetClassNameA(h, cls, sizeof cls) && strcmp(cls, "Valve001") == 0) {
        *(HWND *)out = h;
        return FALSE;
    }
    return TRUE;
}

bool Down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

// Returns true when the key is the mod's and the game must not see it.
bool OnKeyDown(int vk, bool repeat)
{
    bool ctrl = Down(VK_CONTROL), shift = Down(VK_SHIFT), alt = Down(VK_MENU);
    if (alt) return false;
    if (ctrl && vk == 'M') {
        if (!repeat) ModMenuToggle();
        return true;
    }
    if (ModMenuIsOpen()) {
        if (!ctrl) ModMenuKey(vk, shift, repeat);
        return true;
    }
    if (ctrl) return false;
    if (shift && (vk == VK_UP || vk == VK_DOWN)) {
        NavPitchStep(vk == VK_UP ? -1 : 1);
        return true;
    }
    switch (vk) {
    case VK_F1:
        if (!repeat) NavSayFacing();
        return true;
    case 'N':
        if (!repeat && !shift && NavInLevel()) {
            ObjectiveLocate();
            return true;
        }
        return false;
    case VK_HOME:
        if (!repeat && !shift && NavInLevel()) {
            ObjectiveSayWhere();
            return true;
        }
        return false;
    case VK_F2:
        if (!repeat) CaptionsHistory(shift ? 1 : -1);
        return true;
    case VK_F3:
        if (!repeat && !shift) RepeatLast();
        return true;
    case VK_F4:
        if (!repeat) {
            if (shift)
                MenuDump("key");
            else
                MenuReadScreen();
        }
        return true;
    case VK_ESCAPE:
        return !repeat && !shift && MenuEscape();
    }
    return false;
}

LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (g_depth == 0) {
        g_depth++;
        bool eat = false;
        __try {
            if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
                bool repeat = (l & (1 << 30)) != 0;
                eat = OnKeyDown((int)w, repeat);
                if (!eat && !repeat && !ModMenuIsOpen()) {
                    bool mods = Down(VK_SHIFT) || Down(VK_CONTROL) || Down(VK_MENU);
                    NavLookKey((int)w, true, mods);
                    if (!mods) MarkersKey((int)w);
                    if (!mods) SonarKey((int)w);
                }
                g_swallowChar = eat;
            } else if (m == WM_KEYUP || m == WM_SYSKEYUP) {
                NavLookKey((int)w, false, false);
            } else if (m == WM_KILLFOCUS || (m == WM_ACTIVATEAPP && !w)) {
                NavLookKey(0, false, false);
            } else if (m == WM_CHAR || m == WM_SYSCHAR || m == WM_DEADCHAR) {
                eat = g_swallowChar || ModMenuIsOpen();
                g_swallowChar = false;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("input: exception 0x%08lx", GetExceptionCode());
        }
        g_depth--;
        if (eat) return 0;
    }
    return g_unicode ? CallWindowProcW(g_prev, h, m, w, l) : CallWindowProcA(g_prev, h, m, w, l);
}

} // namespace

bool InputInstalled() { return g_prev != nullptr; }

void InputTick()
{
    double t = Now();
    if (t - g_lastCheck < 1.0) return;
    g_lastCheck = t;
    if (!g_hwnd || !IsWindow(g_hwnd)) {
        g_hwnd = nullptr;
        g_prev = nullptr;
        EnumWindows(FindGameWindow, (LPARAM)&g_hwnd);
        if (!g_hwnd) return;
    }
    if (g_prev) {
        // If something subclasses over us later, our proc still runs inside its chain; re-subclassing
        // would loop, so only note it.
        static bool noted = false;
        LONG_PTR cur = g_unicode ? GetWindowLongPtrW(g_hwnd, GWLP_WNDPROC) : GetWindowLongPtrA(g_hwnd, GWLP_WNDPROC);
        if (cur != (LONG_PTR)&Proc && !noted) {
            noted = true;
            Log("input: window proc replaced after ours");
        }
        return;
    }
    g_unicode = IsWindowUnicode(g_hwnd) != 0;
    LONG_PTR prev = g_unicode ? SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)&Proc)
                              : SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, (LONG_PTR)&Proc);
    if (!prev) {
        Log("input: subclass failed (%lu)", GetLastError());
        return;
    }
    g_prev = (WNDPROC)prev;
    Log("input: game window %p subclassed (%s)", (void *)g_hwnd, g_unicode ? "unicode" : "ansi");
}

void InputRemove()
{
    if (!g_hwnd || !g_prev) return;
    LONG_PTR cur = g_unicode ? GetWindowLongPtrW(g_hwnd, GWLP_WNDPROC) : GetWindowLongPtrA(g_hwnd, GWLP_WNDPROC);
    if (cur == (LONG_PTR)&Proc) {
        if (g_unicode)
            SetWindowLongPtrW(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_prev);
        else
            SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, (LONG_PTR)g_prev);
    } else {
        Log("input: window proc was replaced after us; leaving it");
    }
    g_prev = nullptr;
}

} // namespace p2a
