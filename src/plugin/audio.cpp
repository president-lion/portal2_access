#include "audio.h"
#include "log.h"
#include "synth.h"
#include <windows.h>
#include <mmsystem.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#pragma comment(lib, "winmm.lib")

namespace p2a {

struct Sound {
    std::vector<float> data; // mono, 44.1 kHz
};

namespace {

const int kRate = 44100;
const int kFrames = 512; // per buffer, about 12 ms
const int kBuffers = 4;
const int kMaxVoices = 32;

struct Voice {
    const Sound *s = nullptr;
    double pos = 0, rate = 1;
    float gl = 0, gr = 0;
};

CRITICAL_SECTION g_lock;
bool g_lockInit = false;
Voice g_voices[kMaxVoices];
HWAVEOUT g_out = nullptr;
WAVEHDR g_hdr[kBuffers];
short g_pcm[kBuffers][kFrames * 2];
HANDLE g_event = nullptr;
HANDLE g_thread = nullptr;
volatile bool g_run = false;
bool g_silent = false;

void Mix(short *out)
{
    static float acc[kFrames * 2];
    memset(acc, 0, sizeof acc);
    EnterCriticalSection(&g_lock);
    for (auto &v : g_voices) {
        if (!v.s) continue;
        const std::vector<float> &d = v.s->data;
        size_t n = d.size();
        for (int i = 0; i < kFrames; i++) {
            size_t k = (size_t)v.pos;
            if (k + 1 >= n) {
                v.s = nullptr;
                break;
            }
            float f = (float)(v.pos - k);
            float x = d[k] + (d[k + 1] - d[k]) * f;
            acc[i * 2] += x * v.gl;
            acc[i * 2 + 1] += x * v.gr;
            v.pos += v.rate;
        }
    }
    LeaveCriticalSection(&g_lock);
    SynthMixAll(acc, kFrames);
    if (g_silent) {
        // Silent test run: nothing is played; the level is logged so a test can tell sound was made.
        float peak = 0;
        for (int i = 0; i < kFrames * 2; i++) peak = fabsf(acc[i]) > peak ? fabsf(acc[i]) : peak;
        static double lastLog = 0;
        if (peak > 0.001f && Now() - lastLog > 0.1) {
            lastLog = Now();
            char buf[64];
            _snprintf_s(buf, _TRUNCATE, "mix peak %.3f", peak);
            LogTo("nav.log", buf);
        }
    }
    for (int i = 0; i < kFrames * 2; i++) {
        float x = acc[i];
        if (x > 1) x = 1;
        if (x < -1) x = -1;
        out[i] = (short)(x * 32000);
    }
}

DWORD WINAPI SilentThread(void *)
{
    static short scratch[kFrames * 2];
    while (g_run) {
        Mix(scratch);
        Sleep(11);
    }
    return 0;
}

DWORD WINAPI AudioThread(void *)
{
    while (g_run) {
        for (int b = 0; b < kBuffers; b++) {
            if (g_hdr[b].dwFlags & WHDR_DONE) {
                Mix(g_pcm[b]);
                g_hdr[b].dwFlags &= ~WHDR_DONE;
                waveOutWrite(g_out, &g_hdr[b], sizeof(WAVEHDR));
            }
        }
        WaitForSingleObject(g_event, 20);
    }
    return 0;
}

bool ReadWav(const std::string &path, Sound &out)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<unsigned char> b;
    unsigned char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    if (b.size() < 44 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) return false;
    int ch = 0, rate = 0, bits = 0, fmt = 0;
    size_t p = 12;
    while (p + 8 <= b.size()) {
        uint32_t id, len;
        memcpy(&id, &b[p], 4);
        memcpy(&len, &b[p + 4], 4);
        size_t body = p + 8;
        if (body + len > b.size()) len = (uint32_t)(b.size() - body);
        if (!memcmp(&b[p], "fmt ", 4) && len >= 16) {
            fmt = b[body] | (b[body + 1] << 8);
            ch = b[body + 2] | (b[body + 3] << 8);
            memcpy(&rate, &b[body + 4], 4);
            bits = b[body + 14] | (b[body + 15] << 8);
        } else if (!memcmp(&b[p], "data", 4) && ch > 0 && rate > 0) {
            int bytes = bits / 8;
            if (!((fmt == 1 && (bits == 16 || bits == 8)) || (fmt == 3 && bits == 32))) return false;
            size_t frames = len / (bytes * ch);
            std::vector<float> mono(frames);
            for (size_t i = 0; i < frames; i++) {
                float s = 0;
                for (int c = 0; c < ch; c++) {
                    const unsigned char *q = &b[body + (i * ch + c) * bytes];
                    if (bits == 16)
                        s += (short)(q[0] | (q[1] << 8)) / 32768.0f;
                    else if (bits == 8)
                        s += (q[0] - 128) / 128.0f;
                    else {
                        float v;
                        memcpy(&v, q, 4);
                        s += v;
                    }
                }
                mono[i] = s / ch;
            }
            // Resample to 44.1 kHz (linear).
            double step = (double)rate / kRate;
            size_t outN = (size_t)(frames / step);
            out.data.resize(outN + 1);
            for (size_t i = 0; i < outN; i++) {
                double x = i * step;
                size_t k = (size_t)x;
                float fr = (float)(x - k);
                float a = mono[k], c2 = k + 1 < frames ? mono[k + 1] : a;
                out.data[i] = a + (c2 - a) * fr;
            }
            out.data[outN] = 0;
            return true;
        }
        p = body + len + (len & 1);
    }
    return false;
}

} // namespace

void AudioInit()
{
    if (!g_lockInit) {
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;
    }
    if (HasLaunchFlag("-p2a_nospeech") || HasLaunchFlag("-p2a_nosound")) {
        Log("audio: silent run, device not opened; mixing to nowhere");
        g_silent = true;
        g_run = true;
        g_thread = CreateThread(nullptr, 0, SilentThread, nullptr, 0, nullptr);
        return;
    }
    WAVEFORMATEX wf = {};
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = kRate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = kRate * 4;
    g_event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    MMRESULT r = waveOutOpen(&g_out, WAVE_MAPPER, &wf, (DWORD_PTR)g_event, 0, CALLBACK_EVENT);
    if (r != MMSYSERR_NOERROR) {
        Log("audio: waveOutOpen failed (%u)", r);
        g_out = nullptr;
        return;
    }
    for (int b = 0; b < kBuffers; b++) {
        memset(&g_hdr[b], 0, sizeof(WAVEHDR));
        memset(g_pcm[b], 0, sizeof g_pcm[b]);
        g_hdr[b].lpData = (LPSTR)g_pcm[b];
        g_hdr[b].dwBufferLength = sizeof g_pcm[b];
        waveOutPrepareHeader(g_out, &g_hdr[b], sizeof(WAVEHDR));
        g_hdr[b].dwFlags |= WHDR_DONE;
    }
    g_run = true;
    g_thread = CreateThread(nullptr, 0, AudioThread, nullptr, 0, nullptr);
    Log("audio: output open");
}

void AudioShutdown()
{
    if (g_silent) {
        g_run = false;
        if (g_thread) {
            WaitForSingleObject(g_thread, 1000);
            CloseHandle(g_thread);
            g_thread = nullptr;
        }
        return;
    }
    if (!g_out) return;
    g_run = false;
    SetEvent(g_event);
    if (g_thread) {
        WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    waveOutReset(g_out);
    for (int b = 0; b < kBuffers; b++) waveOutUnprepareHeader(g_out, &g_hdr[b], sizeof(WAVEHDR));
    waveOutClose(g_out);
    g_out = nullptr;
    CloseHandle(g_event);
    g_event = nullptr;
}

Sound *SoundLoad(const char *name, Sound *(*synth)())
{
    Sound *s = new Sound;
    std::string path = ModDir() + "sounds\\" + name + ".wav";
    if (ReadWav(path, *s)) {
        Log("audio: %s from %s", name, path.c_str());
        return s;
    }
    delete s;
    return synth();
}

Sound *SoundSynthBlip()
{
    Sound *s = new Sound;
    const double len = 0.075, f0 = 560, glide = 0.82;
    int n = (int)(len * kRate);
    s->data.resize(n + 1);
    double ph = 0;
    for (int i = 0; i < n; i++) {
        double t = (double)i / kRate, u = t / len;
        double f = f0 * (1.0 - (1.0 - glide) * u);
        ph += 2 * 3.14159265358979 * f / kRate;
        double env = (t < 0.004 ? t / 0.004 : 1.0) * exp(-u * 4.5);
        s->data[i] = (float)((sin(ph) + 0.25 * sin(2 * ph)) * env * 0.8);
    }
    s->data[n] = 0;
    return s;
}

void Play(Sound *s, float volume, float pan, float rate)
{
    if (!s || s->data.size() < 2 || !g_lockInit) return;
    if (pan < -1) pan = -1;
    if (pan > 1) pan = 1;
    float a = (pan + 1) * 0.25f * 3.14159265f; // equal power
    float gl = cosf(a) * volume, gr = sinf(a) * volume;
    EnterCriticalSection(&g_lock);
    Voice *slot = nullptr;
    for (auto &v : g_voices)
        if (!v.s) {
            slot = &v;
            break;
        }
    if (slot) {
        slot->s = s;
        slot->pos = 0;
        slot->rate = rate;
        slot->gl = gl;
        slot->gr = gr;
    }
    LeaveCriticalSection(&g_lock);
}

} // namespace p2a
