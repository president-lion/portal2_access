#include "speech.h"
#include "log.h"
#include <windows.h>
#include <prism.h>

namespace p2a {

#ifndef PRISM_ALREADY_INITIALIZED
#define PRISM_ALREADY_INITIALIZED 15
#endif

typedef PrismConfig(__cdecl *config_init_t)(void);
typedef PrismContext *(__cdecl *init_t)(PrismConfig *);
typedef void(__cdecl *shutdown_t)(PrismContext *);
typedef size_t(__cdecl *reg_count_t)(PrismContext *);
typedef PrismBackendId(__cdecl *reg_id_at_t)(PrismContext *, size_t);
typedef const char *(__cdecl *reg_name_t)(PrismContext *, PrismBackendId);
typedef PrismBackend *(__cdecl *acquire_best_t)(PrismContext *);
typedef PrismError(__cdecl *backend_init_t)(PrismBackend *);
typedef uint64_t(__cdecl *features_t)(PrismBackend *);
typedef const char *(__cdecl *backend_name_t)(PrismBackend *);
typedef PrismError(__cdecl *speak_t)(PrismBackend *, const char *, bool);
typedef PrismError(__cdecl *stop_t)(PrismBackend *);

static HMODULE g_dll;
static PrismContext *g_ctx;
static PrismBackend *g_backend;
static bool g_useOutput, g_canStop, g_silent;
static shutdown_t p_shutdown;
static speak_t p_speak, p_output;
static stop_t p_stop;
static std::string g_last;
static std::string g_lastLine;
static double g_lastTime = -10;

void SpeechInit()
{
    g_silent = HasLaunchFlag("-p2a_nospeech");
    std::string path = ModDir() + "prism.dll";
    g_dll = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_dll) {
        Log("speech: could not load %s (error %lu)", path.c_str(), GetLastError());
        return;
    }
    auto config_init = (config_init_t)GetProcAddress(g_dll, "prism_config_init");
    auto init = (init_t)GetProcAddress(g_dll, "prism_init");
    auto reg_count = (reg_count_t)GetProcAddress(g_dll, "prism_registry_count");
    auto reg_id_at = (reg_id_at_t)GetProcAddress(g_dll, "prism_registry_id_at");
    auto reg_name = (reg_name_t)GetProcAddress(g_dll, "prism_registry_name");
    auto acquire_best = (acquire_best_t)GetProcAddress(g_dll, "prism_registry_acquire_best");
    auto backend_init = (backend_init_t)GetProcAddress(g_dll, "prism_backend_initialize");
    auto features = (features_t)GetProcAddress(g_dll, "prism_backend_get_features");
    auto backend_name = (backend_name_t)GetProcAddress(g_dll, "prism_backend_name");
    p_shutdown = (shutdown_t)GetProcAddress(g_dll, "prism_shutdown");
    p_speak = (speak_t)GetProcAddress(g_dll, "prism_backend_speak");
    p_output = (speak_t)GetProcAddress(g_dll, "prism_backend_output");
    p_stop = (stop_t)GetProcAddress(g_dll, "prism_backend_stop");
    if (!config_init || !init || !acquire_best || !backend_init || !features || !p_speak) {
        Log("speech: prism.dll is missing exports");
        return;
    }
    PrismConfig cfg = config_init();
    g_ctx = init(&cfg);
    if (!g_ctx) {
        Log("speech: prism_init failed");
        return;
    }
    if (reg_count && reg_id_at && reg_name) {
        size_t n = reg_count(g_ctx);
        for (size_t i = 0; i < n; i++) {
            const char *nm = reg_name(g_ctx, reg_id_at(g_ctx, i));
            Log("speech: backend %u: %s", (unsigned)i, nm ? nm : "?");
        }
    }
    if (g_silent) {
        Log("speech: silent test run, no backend acquired");
        return;
    }
    g_backend = acquire_best(g_ctx);
    if (!g_backend) {
        Log("speech: no screen reader or speech backend available");
        return;
    }
    PrismError rc = backend_init(g_backend);
    uint64_t f = features(g_backend);
    g_useOutput = (f & PRISM_BACKEND_SUPPORTS_OUTPUT) && p_output;
    g_canStop = (f & PRISM_BACKEND_SUPPORTS_STOP) && p_stop;
    Log("speech: using %s (init %d, output %d, stop %d)", backend_name ? backend_name(g_backend) : "?", (int)rc,
        (int)g_useOutput, (int)g_canStop);
}

void SpeechShutdown()
{
    if (g_ctx && p_shutdown) p_shutdown(g_ctx);
    g_ctx = nullptr;
    g_backend = nullptr;
    // prism.dll stays loaded: freeing it while its worker threads wind down can crash.
}

static void Emit(const std::string &text, bool interrupt)
{
    if (text.empty()) return;
    double t = Now();
    // Repeat filter: the same line within 400 ms is dropped.
    if (text == g_lastLine && t - g_lastTime < 0.4) return;
    g_lastLine = text;
    g_lastTime = t;
    g_last = text;
    std::string line = std::string(interrupt ? "! " : "+ ") + text;
    LogTo("speech.log", line.c_str());
    if (!g_backend) return;
    if (g_useOutput)
        p_output(g_backend, text.c_str(), interrupt);
    else
        p_speak(g_backend, text.c_str(), interrupt);
}

void Speak(const std::string &text, bool interrupt) { Emit(text, interrupt); }
void SpeakQueued(const std::string &text) { Emit(text, false); }

void RepeatLast()
{
    if (g_last.empty()) return;
    std::string s = g_last;
    g_lastLine.clear();
    Emit(s, true);
}

void StopSpeech()
{
    if (g_backend && g_canStop) p_stop(g_backend);
}

const std::string &LastSpoken() { return g_last; }

} // namespace p2a
