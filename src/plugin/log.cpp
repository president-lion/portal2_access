#include "log.h"
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <map>
#include <mutex>

namespace p2a {

static std::string g_dir;
static std::map<std::string, FILE *> g_files;
static std::mutex g_mu;
static LARGE_INTEGER g_freq, g_start;

const std::string &ModDir()
{
    if (g_dir.empty()) {
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)&ModDir, &self);
        char path[MAX_PATH] = {0};
        GetModuleFileNameA(self, path, MAX_PATH);
        char *slash = strrchr(path, '\\');
        if (slash) slash[1] = 0;
        g_dir = path;
    }
    return g_dir;
}

double Now()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart - g_start.QuadPart) / double(g_freq.QuadPart);
}

static FILE *OpenLog(const char *name)
{
    auto it = g_files.find(name);
    if (it != g_files.end()) return it->second;
    std::string dir = ModDir() + "logs\\";
    CreateDirectoryA(dir.c_str(), nullptr);
    std::string path = dir + name;
    std::string old = path + ".old";
    MoveFileExA(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
    FILE *f = _fsopen(path.c_str(), "wb", _SH_DENYWR);
    g_files[name] = f;
    return f;
}

// A test run would rotate away the logs of the player's last game. Before it starts its own, the
// player's logs (p2a.log without the test flag) are moved to logs\play\, replacing the ones there.
static void KeepPlayerLogs()
{
    if (!HasLaunchFlag("-p2a_test")) return;
    std::string dir = ModDir() + "logs\\";
    FILE *f = nullptr;
    if (fopen_s(&f, (dir + "p2a.log").c_str(), "rb") || !f) return;
    char head[1024] = {0};
    fread(head, 1, sizeof head - 1, f);
    fclose(f);
    if (strstr(head, "p2a_test") || !strstr(head, "command line")) return;
    std::string keep = dir + "play\\";
    CreateDirectoryA(keep.c_str(), nullptr);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "*.log").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        MoveFileExA((dir + fd.cFileName).c_str(), (keep + fd.cFileName).c_str(), MOVEFILE_REPLACE_EXISTING);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

void LogInit()
{
    KeepPlayerLogs();
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_start);
    SYSTEMTIME st;
    GetLocalTime(&st);
    Log("Portal 2 Access starting %04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour,
        st.wMinute, st.wSecond);
}

void LogShutdown()
{
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto &kv : g_files)
        if (kv.second) fclose(kv.second);
    g_files.clear();
}

void LogTo(const char *file, const char *line)
{
    std::lock_guard<std::mutex> lk(g_mu);
    FILE *f = OpenLog(file);
    if (!f) return;
    fprintf(f, "%9.3f %s\r\n", Now(), line);
    fflush(f);
}

void Log(const char *fmt, ...)
{
    char buf[4096];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(buf, sizeof buf, _TRUNCATE, fmt, ap);
    va_end(ap);
    LogTo("p2a.log", buf);
}

bool HasLaunchFlag(const char *flag)
{
    const char *cl = GetCommandLineA();
    size_t n = strlen(flag);
    for (const char *p = strstr(cl, flag); p; p = strstr(p + 1, flag)) {
        char after = p[n];
        char before = p == cl ? ' ' : p[-1];
        if ((before == ' ' || before == '"') && (after == 0 || after == ' ' || after == '"')) return true;
    }
    return false;
}

std::string WideToUtf8(const wchar_t *w)
{
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

} // namespace p2a
