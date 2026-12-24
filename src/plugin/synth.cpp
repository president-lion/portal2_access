#include "synth.h"
#include "log.h"
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string>
#include <algorithm>
#include <vector>

namespace p2a {

namespace {

typedef void *(__cdecl *cs_open_t)(const char *, double, char *, size_t);
typedef void(__cdecl *cs_close_t)(void *);
typedef void(__cdecl *cs_note_on_t)(void *, unsigned char, float);
typedef void(__cdecl *cs_note_off_t)(void *, unsigned char);
typedef void(__cdecl *cs_macro_t)(void *, unsigned, float);
typedef void(__cdecl *cs_bend_t)(void *, float);
typedef void(__cdecl *cs_process_t)(void *, float *, float *, size_t);
typedef bool(__cdecl *cs_idle_t)(void *);
typedef void(__cdecl *cs_note_at_t)(void *, unsigned char, float, unsigned);

HMODULE g_dll = nullptr;
cs_open_t cs_open;
cs_close_t cs_close;
cs_note_on_t cs_note_on;
cs_note_off_t cs_note_off;
cs_macro_t cs_macro;
cs_bend_t cs_bend;
cs_process_t cs_process;
cs_idle_t cs_idle;
cs_note_at_t cs_note_at;
long long g_now = 0; // samples mixed so far

const double kRate = 44100;
const int kMaxBlock = 4096;

} // namespace

struct SynthCue {
    void *h = nullptr;
    volatile float volume = 1, pan = 0;
    float gl = -1, gr = -1; // gains of the last block, ramped from
    std::string name;
    // The loop (mixer thread, under g_lock).
    std::vector<SynthStep> steps;
    long long loopStart = 0, lengthSamples = 0;
    long long cycle = 0;
    size_t nextStep = 0;
    bool looping = false, once = false;
    std::vector<std::pair<long long, int>> offs; // when each held key is let go
};

namespace {
std::vector<SynthCue *> g_cues;
CRITICAL_SECTION g_lock;
bool g_lockInit = false;
} // namespace

void SynthInit()
{
    if (!g_lockInit) {
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;
    }
    std::string path = ModDir() + "cuesynth.dll";
    g_dll = LoadLibraryExA(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_dll) {
        Log("synth: no cuesynth.dll (%lu); cues use their WAV or built-in sounds", GetLastError());
        return;
    }
#define GETP(n) n = (n##_t)GetProcAddress(g_dll, #n)
    GETP(cs_open);
    GETP(cs_close);
    GETP(cs_note_on);
    GETP(cs_note_off);
    GETP(cs_macro);
    GETP(cs_bend);
    GETP(cs_process);
    GETP(cs_idle);
    GETP(cs_note_at);
#undef GETP
    if (!cs_open || !cs_close || !cs_note_on || !cs_note_off || !cs_macro || !cs_bend || !cs_process || !cs_idle || !cs_note_at) {
        Log("synth: cuesynth.dll is missing entry points");
        FreeLibrary(g_dll);
        g_dll = nullptr;
        return;
    }
    Log("synth: cuesynth.dll loaded");
}

SynthCue *SynthLoad(const char *name)
{
    if (!g_dll) return nullptr;
    std::string path = ModDir() + "sounds\\" + name + ".calmsynth";
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::string text;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);
    char err[512] = {};
    double t0 = Now();
    void *h = cs_open(text.c_str(), kRate, err, sizeof err);
    if (!h) {
        Log("synth: %s failed: %s", path.c_str(), err);
        return nullptr;
    }
    SynthCue *c = new SynthCue;
    c->h = h;
    c->name = name;
    EnterCriticalSection(&g_lock);
    g_cues.push_back(c);
    LeaveCriticalSection(&g_lock);
    Log("synth: %s loaded in %.0f ms", name, (Now() - t0) * 1000);
    return c;
}

void SynthShutdown()
{
    if (!g_lockInit) return;
    EnterCriticalSection(&g_lock);
    for (auto *c : g_cues) {
        if (c->h && cs_close) cs_close(c->h);
        delete c;
    }
    g_cues.clear();
    LeaveCriticalSection(&g_lock);
    // The DLL stays loaded: unloading Rust code with live thread-locals is not worth the risk.
}

void SynthNoteOn(SynthCue *c, int key, float velocity)
{
    if (c && c->h) cs_note_on(c->h, (unsigned char)key, velocity);
}
void SynthNoteOff(SynthCue *c, int key)
{
    if (c && c->h) cs_note_off(c->h, (unsigned char)key);
}
void SynthBend(SynthCue *c, float bend)
{
    if (c && c->h) cs_bend(c->h, bend);
}
void SynthMacro(SynthCue *c, int index, float value)
{
    if (c && c->h) cs_macro(c->h, (unsigned)index, value);
}
void SynthLevel(SynthCue *c, float volume, float pan)
{
    if (!c) return;
    c->volume = volume;
    c->pan = pan < -1 ? -1 : pan > 1 ? 1 : pan;
}

void SynthLoop(SynthCue *c, const SynthStep *steps, int count, double length, bool once, SynthCue *syncWith)
{
    if (!c || !c->h || count <= 0) return;
    EnterCriticalSection(&g_lock);
    for (auto &o : c->offs) cs_note_at(c->h, (unsigned char)o.second, 0, 0);
    c->offs.clear();
    c->steps.assign(steps, steps + count);
    std::sort(c->steps.begin(), c->steps.end(), [](const SynthStep &a, const SynthStep &b) { return a.at < b.at; });
    c->lengthSamples = (long long)(length * kRate);
    if (c->lengthSamples < 1) c->lengthSamples = 1;
    c->loopStart = -1; // starts with the mixer's next block
    c->cycle = 0;
    if (syncWith && syncWith->looping) {
        // The same grid as the other loop; steps already past this cycle are skipped in RunLoop.
        c->loopStart = syncWith->loopStart;
        c->cycle = c->loopStart >= 0 && g_now > c->loopStart ? (g_now - c->loopStart) / c->lengthSamples : 0;
    }
    c->nextStep = 0;
    c->once = once;
    c->looping = true;
    LeaveCriticalSection(&g_lock);
}

void SynthLoopStop(SynthCue *c)
{
    if (!c || !c->h) return;
    EnterCriticalSection(&g_lock);
    c->looping = false;
    for (auto &o : c->offs) cs_note_at(c->h, (unsigned char)o.second, 0, 0);
    c->offs.clear();
    LeaveCriticalSection(&g_lock);
}

bool SynthLoopRunning(SynthCue *c) { return c && c->looping; }

// Plays the loop's notes that fall in this block, each at its frame.
static void RunLoop(SynthCue *c, int frames)
{
    long long end = g_now + frames;
    for (size_t i = 0; i < c->offs.size();) {
        if (c->offs[i].first < end) {
            long long at = c->offs[i].first - g_now;
            cs_note_at(c->h, (unsigned char)c->offs[i].second, 0, (unsigned)(at < 0 ? 0 : at));
            c->offs.erase(c->offs.begin() + i);
        } else
            i++;
    }
    if (c->looping && c->loopStart < 0) c->loopStart = g_now;
    while (c->looping && !c->steps.empty()) {
        const SynthStep &st = c->steps[c->nextStep];
        long long t = c->loopStart + c->cycle * c->lengthSamples + (long long)(st.at * kRate);
        if (t >= end) break;
        long long at = t - g_now;
        if (at < 0) { // already past: a loop joined in time with another
            if (++c->nextStep >= c->steps.size()) {
                c->nextStep = 0;
                c->cycle++;
                if (c->once) c->looping = false;
            }
            continue;
        }
        cs_note_at(c->h, (unsigned char)st.key, st.velocity, (unsigned)at);
        long long off = t + (long long)(st.gate * kRate);
        if (off < end) {
            cs_note_at(c->h, (unsigned char)st.key, 0, (unsigned)(off - g_now < 0 ? 0 : off - g_now));
        } else {
            c->offs.push_back({off, st.key});
        }
        if (++c->nextStep >= c->steps.size()) {
            c->nextStep = 0;
            c->cycle++;
            if (c->once) c->looping = false;
        }
    }
}

void SynthMixAll(float *acc, int frames)
{
    if (!g_dll || !g_lockInit || frames > kMaxBlock) return;
    static float l[kMaxBlock], r[kMaxBlock];
    EnterCriticalSection(&g_lock);
    for (auto *c : g_cues) {
        if (!c->h) continue;
        if (c->looping || !c->offs.empty()) RunLoop(c, frames);
        if (cs_idle(c->h)) {
            c->gl = c->gr = -1;
            continue;
        }
        cs_process(c->h, l, r, (size_t)frames);
        float a = (c->pan + 1) * 0.25f * 3.14159265f;
        // Equal-power pan of the patch's own stereo, normalised so the centre keeps its level; ramped
        // across the block from the last block's gains so moving sources do not click.
        float gl = cosf(a) * 1.41421356f * c->volume, gr = sinf(a) * 1.41421356f * c->volume;
        float gl0 = c->gl < 0 ? gl : c->gl, gr0 = c->gr < 0 ? gr : c->gr;
        for (int i = 0; i < frames; i++) {
            float k = (float)(i + 1) / frames;
            acc[i * 2] += l[i] * (gl0 + (gl - gl0) * k);
            acc[i * 2 + 1] += r[i] * (gr0 + (gr - gr0) * k);
        }
        c->gl = gl;
        c->gr = gr;
    }
    g_now += frames;
    LeaveCriticalSection(&g_lock);
}

} // namespace p2a
