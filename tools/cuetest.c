/* Offline check of cuesynth.dll: opens each patch, plays it, and times the rendering. No audio device.
   Usage: cuetest <cuesynth.dll> <patch.calmsynth>... */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef void *(__cdecl *open_t)(const char *, double, char *, size_t);
typedef void(__cdecl *close_t)(void *);
typedef void(__cdecl *note_t)(void *, unsigned char, float);
typedef void(__cdecl *off_t2)(void *, unsigned char);
typedef void(__cdecl *bend_t)(void *, float);
typedef void(__cdecl *process_t)(void *, float *, float *, size_t);
typedef int(__cdecl *idle_t)(void *);
typedef void(__cdecl *macro_t)(void *, unsigned, float);

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = (char *)malloc(n + 1);
    fread(b, 1, n, f);
    b[n] = 0;
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    HMODULE dll;
    open_t cs_open;
    close_t cs_close;
    note_t cs_note_on;
    off_t2 cs_note_off;
    bend_t cs_bend;
    process_t cs_process;
    idle_t cs_idle;
    macro_t cs_macro;
    int i, fails = 0;
    LARGE_INTEGER freq;
    if (argc < 3) return 2;
    dll = LoadLibraryExA(argv[1], NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) {
        printf("FAIL load %lu\n", GetLastError());
        return 1;
    }
    cs_open = (open_t)GetProcAddress(dll, "cs_open");
    cs_close = (close_t)GetProcAddress(dll, "cs_close");
    cs_note_on = (note_t)GetProcAddress(dll, "cs_note_on");
    cs_note_off = (off_t2)GetProcAddress(dll, "cs_note_off");
    cs_bend = (bend_t)GetProcAddress(dll, "cs_bend");
    cs_process = (process_t)GetProcAddress(dll, "cs_process");
    cs_idle = (idle_t)GetProcAddress(dll, "cs_idle");
    cs_macro = (macro_t)GetProcAddress(dll, "cs_macro");
    if (!cs_open || !cs_close || !cs_note_on || !cs_note_off || !cs_bend || !cs_process || !cs_idle) {
        printf("FAIL exports\n");
        return 1;
    }
    QueryPerformanceFrequency(&freq);
    for (i = 2; i < argc; i++) {
        char err[512] = {0};
        char *text = slurp(argv[i]);
        void *s;
        static float l[512], r[512];
        int block, blocks = 0;
        double peak = 0, peakLow = 0, peakHigh = 0, worst = 0, total = 0;
        int crossLow = 0, crossHigh = 0;
        float prev = 0;
        LARGE_INTEGER a, b;
        if (!text) {
            printf("FAIL read %s\n", argv[i]);
            fails++;
            continue;
        }
        QueryPerformanceCounter(&a);
        s = cs_open(text, 44100, err, sizeof err);
        QueryPerformanceCounter(&b);
        if (!s) {
            printf("FAIL open %s: %s\n", argv[i], err);
            fails++;
            continue;
        }
        printf("%s: opened in %.1f ms, idle %d\n", argv[i], (b.QuadPart - a.QuadPart) * 1000.0 / freq.QuadPart, cs_idle(s));
        /* macro 1 fully up (the objective pad's filter); the others have no macro */
        cs_macro(s, 0, 1.0f);
        cs_note_on(s, 69, 0.8f);
        /* one second: the bend sweeps from an octave down to an octave up, then the key is released */
        for (block = 0; block < 600; block++) {
            int k;
            double ms;
            if (block < 86) cs_bend(s, -1.0f + 2.0f * block / 85.0f);
            if (block == 86) cs_note_off(s, 69);
            QueryPerformanceCounter(&a);
            cs_process(s, l, r, 512);
            QueryPerformanceCounter(&b);
            ms = (b.QuadPart - a.QuadPart) * 1000.0 / freq.QuadPart;
            total += ms;
            if (block > 2 && ms > worst) worst = ms;
            blocks++;
            for (k = 0; k < 512; k++) {
                double v = fabs(l[k]) > fabs(r[k]) ? fabs(l[k]) : fabs(r[k]);
                if (v > peak) peak = v;
                if (prev < 0 && l[k] >= 0) {
                    if (block >= 3 && block < 8) crossLow++;
                    if (block >= 80 && block < 85) crossHigh++;
                }
                prev = l[k];
                if (block < 10 && v > peakLow) peakLow = v;
                if (block > 76 && block < 86 && v > peakHigh) peakHigh = v;
            }
        }
        printf("  %d blocks of 512: %.3f ms average, %.3f ms worst (a block lasts 11.6 ms)\n", blocks, total / blocks, worst);
        printf("  pitch near the sweep's start %.0f Hz, near its end %.0f Hz\n", crossLow / (5 * 512 / 44100.0), crossHigh / (5 * 512 / 44100.0));
        printf("  peak %.3f (start %.3f, end of sweep %.3f), idle after release %d\n", peak, peakLow, peakHigh, cs_idle(s));
        if (peak < 0.01) {
            printf("FAIL silent\n");
            fails++;
        }
        if (!cs_idle(s)) {
            printf("FAIL still sounding\n");
            fails++;
        }
        cs_close(s);
        free(text);
    }
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
