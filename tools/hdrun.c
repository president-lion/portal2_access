/*
 * hdrun - run the game on a hidden desktop for silent, focus-free tests.
 *
 *   hdrun launch <workdir> <exe> [args...]   start on desktop "p2a_test", print the PID
 *   hdrun key <pid> <vk> [tap|down|up]       post a key message to the process's windows
 *   hdrun char <pid> <code>                  post WM_CHAR
 *   hdrun wins <pid>                         list the process's top-level windows
 *   hdrun kill <pid>                         terminate it
 *
 * Nothing here touches the visible desktop, so the user's focus and screen reader are
 * left alone.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DESK_NAME "p2a_test"

typedef struct { DWORD pid; HWND list[64]; int n; } WinFind;

static BOOL CALLBACK enum_cb(HWND h, LPARAM lp)
{
    WinFind *wf = (WinFind *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == wf->pid && wf->n < 64)
        wf->list[wf->n++] = h;
    return TRUE;
}

static int find_windows(DWORD pid, WinFind *wf)
{
    HDESK d;
    wf->pid = pid;
    wf->n = 0;
    d = OpenDesktopA(DESK_NAME, 0, FALSE, GENERIC_ALL);
    if (d && !SetThreadDesktop(d)) fprintf(stderr, "SetThreadDesktop failed %lu\n", GetLastError());
    if (!d) fprintf(stderr, "OpenDesktop failed %lu\n", GetLastError());
    if (d) {
        EnumDesktopWindows(d, enum_cb, (LPARAM)wf);
    }
    if (wf->n == 0)
        EnumWindows(enum_cb, (LPARAM)wf);
    return wf->n;
}

static HWND main_window(DWORD pid)
{
    WinFind wf;
    int i;
    char cls[128];
    find_windows(pid, &wf);
    for (i = 0; i < wf.n; i++) {
        GetClassNameA(wf.list[i], cls, sizeof cls);
        if (strcmp(cls, "Valve001") == 0)
            return wf.list[i];
    }
    return wf.n ? wf.list[0] : NULL;
}

static int do_launch(int argc, char **argv)
{
    char cmd[4096];
    int i;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HDESK desk;

    desk = CreateDesktopA(DESK_NAME, NULL, NULL, 0, GENERIC_ALL, NULL);
    if (!desk) {
        fprintf(stderr, "CreateDesktop failed %lu\n", GetLastError());
        return 1;
    }
    cmd[0] = 0;
    for (i = 3; i < argc; i++) {
        if (i > 3) strcat_s(cmd, sizeof cmd, " ");
        if (strchr(argv[i], ' ')) {
            strcat_s(cmd, sizeof cmd, "\"");
            strcat_s(cmd, sizeof cmd, argv[i]);
            strcat_s(cmd, sizeof cmd, "\"");
        } else {
            strcat_s(cmd, sizeof cmd, argv[i]);
        }
    }
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.lpDesktop = DESK_NAME;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNOACTIVATE;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, argv[2], &si, &pi)) {
        fprintf(stderr, "CreateProcess failed %lu\n", GetLastError());
        return 1;
    }
    printf("%lu\n", pi.dwProcessId);
    fflush(stdout);
    {
        /* Keep our desktop handle open until the game has a window on it; closing it
           earlier lets Windows destroy the desktop before the game attaches. */
        int t;
        for (t = 0; t < 600; t++) {
            DWORD code = 0;
            if (GetExitCodeProcess(pi.hProcess, &code) && code != STILL_ACTIVE) break;
            if (main_window(pi.dwProcessId)) break;
            Sleep(100);
        }
    }
    if (getenv("HDRUN_WAIT")) {
        DWORD code = 0;
        WaitForSingleObject(pi.hProcess, (DWORD)atoi(getenv("HDRUN_WAIT")));
        GetExitCodeProcess(pi.hProcess, &code);
        printf("exit 0x%08lx\n", code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    /* The desktop stays alive while the game's threads use it. */
    return 0;
}

static int do_key(DWORD pid, UINT vk, const char *mode)
{
    HWND h = main_window(pid);
    UINT scan;
    LPARAM down, up;
    if (!h) {
        fprintf(stderr, "no window\n");
        return 1;
    }
    scan = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    down = 1 | (scan << 16);
    up = 1 | (scan << 16) | (1u << 30) | (1u << 31);
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_HOME ||
        vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_INSERT || vk == VK_DELETE) {
        down |= 1 << 24;
        up |= 1 << 24;
    }
    if (strcmp(mode, "up") != 0)
        PostMessageA(h, WM_KEYDOWN, vk, down);
    if (strcmp(mode, "tap") == 0)
        Sleep(60);
    if (strcmp(mode, "down") != 0)
        PostMessageA(h, WM_KEYUP, vk, up);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "launch") == 0)
        return do_launch(argc, argv);
    if (argc >= 4 && strcmp(argv[1], "key") == 0)
        return do_key((DWORD)atoi(argv[2]), (UINT)strtoul(argv[3], NULL, 0), argc > 4 ? argv[4] : "tap");
    if (argc >= 4 && strcmp(argv[1], "char") == 0) {
        HWND h = main_window((DWORD)atoi(argv[2]));
        if (!h) return 1;
        PostMessageA(h, WM_CHAR, (WPARAM)strtoul(argv[3], NULL, 0), 1);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "activate") == 0) {
        HWND h = main_window((DWORD)atoi(argv[2]));
        if (!h) return 1;
        PostMessageA(h, WM_ACTIVATEAPP, TRUE, 0);
        PostMessageA(h, WM_ACTIVATE, WA_ACTIVE, 0);
        PostMessageA(h, WM_SETFOCUS, 0, 0);
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "wins") == 0) {
        WinFind wf;
        int i;
        char cls[128], title[256];
        find_windows((DWORD)atoi(argv[2]), &wf);
        for (i = 0; i < wf.n; i++) {
            GetClassNameA(wf.list[i], cls, sizeof cls);
            GetWindowTextA(wf.list[i], title, sizeof title);
            printf("%p %s \"%s\" visible=%d\n", (void *)wf.list[i], cls, title, IsWindowVisible(wf.list[i]));
        }
        return 0;
    }
    if (argc >= 3 && strcmp(argv[1], "kill") == 0) {
        HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)atoi(argv[2]));
        if (!p) return 1;
        TerminateProcess(p, 0);
        CloseHandle(p);
        return 0;
    }
    fprintf(stderr, "usage: hdrun launch|key|char|wins|kill ...\n");
    return 2;
}
