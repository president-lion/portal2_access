#include "sonar.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "synth.h"
#include "trace.h"
#include <math.h>
#include <stdio.h>
#include <vector>

namespace p2a {

namespace {

SynthCue *g_dark = nullptr, *g_buzz = nullptr;
bool g_running = false;
double g_start = 0, g_lastTick = 0, g_length = 4;
float g_startYaw = 0;
int g_plain = 0, g_portalable = 0, g_open = 0; // samples this scan, for the log
bool g_lastPortalable = false;
// The look tone's note: A4, bent up to an octave either way by where you look, as nav.cpp does.
const int kDarkKey = 69, kBuzzKey = 69;
float LookBend(float pitch) { return -pitch / 89.0f; }
const float kRange = 3000;              // units
const float kStartAt = -45;             // degrees right of facing: front left
const float deg = 57.2957795f;

// Seconds for a whole turn: 8 at 0 %, 1.5 at 100 %.
double SweepSeconds() { return 8.0 - settings.sonarSpeed / 100.0 * 6.5; }

void Finish(const char *why)
{
    if (!g_running) return;
    SynthNoteOff(g_dark, kDarkKey);
    SynthNoteOff(g_buzz, kBuzzKey);
    g_running = false;
    char line[160];
    _snprintf_s(line, _TRUNCATE, "sonar %s: %d plain, %d portalable, %d open samples", why, g_plain, g_portalable, g_open);
    LogTo("nav.log", line);
}

} // namespace

void SonarInit()
{
    g_dark = SynthLoad("sonar_dark");
    g_buzz = SynthLoad("sonar_buzz");
}

void SonarStop() { Finish("stopped"); }

bool SonarKey(int vk)
{
    if (vk != 'F' || !g_dark || !g_buzz || !NavInLevel() || GameUIVisible() || !TraceReady()) return false;
    if (g_running) {
        Finish("stopped");
        return true;
    }
    float pitch, yaw;
    if (!NavGetAngles(pitch, yaw)) return false;
    g_running = true;
    g_start = Now();
    g_length = SweepSeconds();
    g_startYaw = yaw;
    g_plain = g_portalable = g_open = 0;
    g_lastPortalable = false;
    SynthLevel(g_dark, 0, 0);
    SynthLevel(g_buzz, 0, 0);
    SynthBend(g_dark, LookBend(pitch));
    SynthBend(g_buzz, LookBend(pitch));
    SynthNoteOn(g_dark, kDarkKey, 0.8f);
    SynthNoteOn(g_buzz, kBuzzKey, 0.8f);
    char line[96];
    _snprintf_s(line, _TRUNCATE, "sonar start: yaw %.0f pitch %.0f, %.1f s", yaw, pitch, g_length);
    LogTo("nav.log", line);
    return true;
}

void SonarTick()
{
    if (!g_running) return;
    double t = Now();
    if (t - g_lastTick < 0.012) return;
    g_lastTick = t;
    if (!NavInLevel() || GameUIVisible()) {
        Finish("interrupted");
        return;
    }
    double progress = (t - g_start) / g_length;
    if (progress >= 1) {
        Finish("done");
        return;
    }
    Vec3 eye;
    float pitch, yaw;
    if (!EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) return;
    // Degrees to the right of the facing the scan began with; clockwise from front left.
    float right = kStartAt + (float)progress * 360.0f;
    float beamYaw = g_startYaw - right; // Source yaw grows to the left
    float cp = cosf(-pitch / deg), sp = sinf(-pitch / deg); // pitch is the live look up/down
    Vec3 dir = {cp * cosf(beamYaw / deg), cp * sinf(beamYaw / deg), sp};
    Vec3 end = {eye.x + dir.x * kRange, eye.y + dir.y * kRange, eye.z + dir.z * kRange};
    TraceHit h;
    if (!TraceLine(eye, end, kMaskShotPortal, nullptr, h)) return;
    bool hit = h.fraction < 1 && !(h.surfaceFlags & 0x4); // not open air or sky
    bool portalable = hit && h.entity == EntAt(0) && !(h.surfaceFlags & 0x20) && !(h.contents & 0x2);
    float dist = h.fraction * kRange;
    SynthBend(g_dark, LookBend(pitch));
    SynthBend(g_buzz, LookBend(pitch));
    float pan = sinf(right / deg);
    float behind = cosf(right / deg) < 0 ? 0.7f : 1.0f; // a little softer behind you
    float closeness = 1 - dist / kRange;
    float level = settings.sonarVolume / 100.0f * (0.25f + 0.75f * closeness * closeness) * behind;
    if (!hit) {
        g_open++;
        SynthLevel(g_dark, 0, pan);
        SynthLevel(g_buzz, 0, pan);
    } else if (portalable) {
        g_portalable++;
        SynthLevel(g_dark, 0, pan);
        SynthLevel(g_buzz, level, pan);
    } else {
        g_plain++;
        SynthLevel(g_dark, level, pan);
        SynthLevel(g_buzz, 0, pan);
    }
    if (hit && portalable != g_lastPortalable) {
        char line[128];
        _snprintf_s(line, _TRUNCATE, "sonar %s at %.0f degrees right, %.0f units", portalable ? "portalable" : "plain", right, dist);
        LogTo("nav.log", line);
    }
    if (hit) g_lastPortalable = portalable;
}

void SonarDumpSpots()
{
    Vec3 eye;
    if (!EntPlayerEye(eye) || !TraceReady()) return;
    struct Cell {
        int n;
        float x, y, z, nx, ny, nz;
    };
    std::vector<Cell> cells;
    for (float p = -86; p <= 86; p += 2) {
        for (float y = 0; y < 360; y += 2) {
            float cp = cosf(p / deg), sp = sinf(p / deg);
            Vec3 end = {eye.x + cp * cosf(y / deg) * kRange, eye.y + cp * sinf(y / deg) * kRange, eye.z + sp * kRange};
            TraceHit h;
            if (!TraceLine(eye, end, kMaskShotPortal, nullptr, h) || h.fraction >= 1) continue;
            if (h.entity != EntAt(0) || (h.surfaceFlags & 0x24) || (h.contents & 0x2)) continue;
            bool merged = false;
            for (auto &c : cells) {
                float dx = c.x / c.n - h.end.x, dy = c.y / c.n - h.end.y, dz = c.z / c.n - h.end.z;
                if (dx * dx + dy * dy + dz * dz < 64 * 64 && c.nx * h.normal.x + c.ny * h.normal.y + c.nz * h.normal.z > 0.9f) {
                    c.n++, c.x += h.end.x, c.y += h.end.y, c.z += h.end.z;
                    merged = true;
                    break;
                }
            }
            if (!merged) cells.push_back({1, h.end.x, h.end.y, h.end.z, h.normal.x, h.normal.y, h.normal.z});
        }
    }
    char line[160];
    _snprintf_s(line, _TRUNCATE, "spots from %.0f %.0f %.0f: %d groups", eye.x, eye.y, eye.z, (int)cells.size());
    LogTo("spots.log", line);
    for (auto &c : cells) {
        _snprintf_s(line, _TRUNCATE, "  %4d hits at %.0f %.0f %.0f normal %.2f %.2f %.2f", c.n, c.x / c.n, c.y / c.n, c.z / c.n, c.nx, c.ny, c.nz);
        LogTo("spots.log", line);
    }
}

} // namespace p2a
