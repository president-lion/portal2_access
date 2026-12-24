#include "objective.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace p2a {

namespace {

SynthCue *g_pad = nullptr;
SynthCue *g_bell = nullptr; // struck with the resolved chord

// The chord, lowest first, and how near (0 far, 1 there) each note comes in. A note leaves a little
// below where it came in, so standing on a threshold does not flicker it.
const int kKeys[] = {53, 60, 67, 70, 72}; // F3 C4 G4 Bb4 C5
const float kIn[] = {0.0f, 0.25f, 0.5f, 0.72f, 0.92f};
const float kHysteresis = 0.04f;
const int kLayers = 5;
bool g_on[kLayers] = {};

std::vector<int> g_conditions; // entity slots of ai_script_conditions, refreshed every few seconds
double g_lastScan = 0;
double g_lastTick = 0;
void *g_current = nullptr; // the condition being followed
char g_lastLogged[128] = "";
double g_lastNearLog = 0;
const float kDegrees = 57.2957795f;

void Scan()
{
    g_conditions.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (e && strcmp(EntClass(e), "ai_script_conditions") == 0) g_conditions.push_back(i);
    }
}

// When the objective is done, the pad resolves: G and B flat give way to A, and the chord becomes
// F major spread over two octaves (F3 A3 C4 F4 A4 C5), held a moment, then let go.
const int kResolved[] = {53, 57, 60, 65, 69, 72};
const int kResolvedCount = 6;
const double kResolveHold = 1.8;
const int kBellKeys[] = {65, 69, 72, 77, 81, 84}; // F4 A4 C5 F5 A5 C6, an octave over the pad
const double kStrum = 0.07;                        // seconds between bell notes, rising
int g_bellNext = 0;
double g_resolveStart = 0;
float g_lastPan = 0;
double g_resolveUntil = 0;
int g_currentSlot = -1;

void ResolvedOff()
{
    for (int i = 0; i < kResolvedCount; i++) SynthNoteOff(g_pad, kResolved[i]);
    for (int i = 0; i < kResolvedCount; i++) SynthNoteOff(g_bell, kBellKeys[i]);
    g_bellNext = kResolvedCount;
    g_resolveUntil = 0;
}

void AllOff()
{
    for (int i = 0; i < kLayers; i++)
        if (g_on[i]) {
            SynthNoteOff(g_pad, kKeys[i]);
            g_on[i] = false;
        }
    if (g_resolveUntil) ResolvedOff();
}


void Resolve(double t)
{
    // Keys the chord shares (F3, C4, C5) sound on; the others are let go as A3, F4 and A4 come in.
    bool sounding[128] = {};
    for (int i = 0; i < kLayers; i++) {
        if (g_on[i]) sounding[kKeys[i]] = true;
        g_on[i] = false;
    }
    for (int i = 0; i < kLayers; i++) {
        bool shared = false;
        for (int j = 0; j < kResolvedCount; j++) shared |= kKeys[i] == kResolved[j];
        if (sounding[kKeys[i]] && !shared) SynthNoteOff(g_pad, kKeys[i]);
    }
    for (int j = 0; j < kResolvedCount; j++)
        if (!sounding[kResolved[j]]) SynthNoteOn(g_pad, kResolved[j], 0.75f);
    SynthMacro(g_pad, 0, 1.0f);
    g_resolveUntil = t + kResolveHold;
    g_resolveStart = t;
    g_bellNext = 0;
    SynthLevel(g_bell, settings.objectiveVolume / 100.0f, g_lastPan);
    LogTo("scan.log", "objective: done, resolving");
}

struct Objective {
    void *cond = nullptr;
    int slot = -1;
    void *target = nullptr;
    float proximity = 0; // units; 0 when only the view counts
    float fov = 360;     // degrees
};

bool Active(int slot, Objective &o)
{
    void *e = EntAt(slot);
    if (!e || strcmp(EntClass(e), "ai_script_conditions") != 0) return false;
    bool disabled = true;
    if (!EntRead(e, "m_fDisabled", disabled) || disabled) return false;
    float prox = 0, fov = 360;
    EntRead(e, "m_flPlayerTargetProximity", prox);
    EntRead(e, "m_flPlayerTargetFOV", fov);
    if (prox <= 0 && fov >= 360) return false; // no test of the player against a target
    uint32_t h = 0xFFFFFFFF;
    void *t = nullptr;
    if (EntRead(e, "m_hTarget", h)) t = EntFromHandle(h);
    if (!t) {
        const char *name = nullptr;
        if (EntRead(e, "m_target", name) && name) t = EntFindByName(name);
    }
    if (!t) return false;
    o.cond = e;
    o.slot = slot;
    o.target = t;
    o.proximity = prox;
    o.fov = fov;
    return true;
}

} // namespace

void ObjectiveInit()
{
    g_pad = SynthLoad("objective");
    g_bell = SynthLoad("bell");
}

void ObjectiveLevelStart()
{
    g_lastScan = 0;
    g_current = nullptr;
    g_lastLogged[0] = 0;
}

void ObjectiveLevelEnd()
{
    AllOff();
    g_conditions.clear();
    g_current = nullptr;
}

void ObjectiveStop() { AllOff(); }

void ObjectiveTick()
{
    if (!g_pad || !EntsReady()) return;
    double t = Now();
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
    if (!settings.objectiveSound || !NavInLevel() || GameUIVisible()) {
        AllOff();
        return;
    }
    if (g_resolveUntil) {
        while (g_bellNext < kResolvedCount && t >= g_resolveStart + g_bellNext * kStrum)
            SynthNoteOn(g_bell, kBellKeys[g_bellNext++], 0.8f);
        if (t < g_resolveUntil) return;
        ResolvedOff();
    }
    // The condition followed is gone from its slot: the game removed it because it was met.
    if (g_current && EntAt(g_currentSlot) != g_current) {
        g_current = nullptr;
        g_currentSlot = -1;
        Resolve(t);
        return;
    }
    if (t - g_lastScan > 2.0) {
        g_lastScan = t;
        Scan();
    }
    Objective o;
    bool found = false;
    for (int slot : g_conditions)
        if (Active(slot, o)) {
            found = true;
            break;
        }
    Vec3 eye, at;
    float pitch, yaw;
    if (!found || !EntPlayerEye(eye) || !EntOrigin(o.target, at) || !NavGetAngles(pitch, yaw)) {
        if (g_current) LogTo("scan.log", "objective: none");
        g_current = nullptr;
        g_currentSlot = -1;
        AllOff();
        return;
    }
    if (o.cond != g_current) {
        g_current = o.cond;
        g_currentSlot = o.slot;
        char line[256];
        _snprintf_s(line, _TRUNCATE, "objective: %s -> %s at %.0f %.0f %.0f, proximity %.0f, fov %.0f", EntName(o.cond),
                    EntName(o.target), at.x, at.y, at.z, o.proximity, o.fov);
        LogTo("scan.log", line);
    }
    float dx = at.x - eye.x, dy = at.y - eye.y, dz = at.z - eye.z;
    float flat = sqrtf(dx * dx + dy * dy);
    float dist = sqrtf(dx * dx + dy * dy + dz * dz);
    // Angle between where you look and the target.
    float cp = cosf(-pitch / kDegrees), sp = sinf(-pitch / kDegrees);
    float vx = cp * cosf(yaw / kDegrees), vy = cp * sinf(yaw / kDegrees), vz = sp;
    float dot = dist > 0.01f ? (vx * dx + vy * dy + vz * dz) / dist : 1;
    float off = acosf(dot < -1 ? -1 : dot > 1 ? 1 : dot) * kDegrees;
    float closeness;
    if (o.proximity > 0) {
        // From far away (eight times the required distance, at least 25 m) to the required distance.
        float farDist = o.proximity * 8 > 1000 ? o.proximity * 8 : 1000;
        closeness = (farDist - dist) / (farDist - o.proximity);
    } else {
        closeness = 1 - off / 180; // only the view counts: nearer means looking closer to it
    }
    closeness = closeness < 0 ? 0 : closeness > 1 ? 1 : closeness;
    // Pan to the target's side: + is to the right. Source yaw turns left as it grows.
    float rel = (atan2f(dy, dx) * kDegrees - yaw) / kDegrees;
    float pan = flat > 1 ? -sinf(rel) : 0;
    SynthLevel(g_pad, settings.objectiveVolume / 100.0f, pan);
    g_lastPan = pan;
    SynthMacro(g_pad, 0, closeness);
    for (int i = 0; i < kLayers; i++) {
        if (!g_on[i] && closeness >= kIn[i]) {
            SynthNoteOn(g_pad, kKeys[i], 0.7f);
            g_on[i] = true;
        } else if (g_on[i] && i > 0 && closeness < kIn[i] - kHysteresis) {
            SynthNoteOff(g_pad, kKeys[i]);
            g_on[i] = false;
        }
    }
    if (t - g_lastNearLog > 0.5) {
        g_lastNearLog = t;
        char line[160];
        _snprintf_s(line, _TRUNCATE, "objective closeness %.2f dist %.0f off %.0f pan %.2f layers %d%d%d%d%d", closeness, dist, off, pan,
                    g_on[0], g_on[1], g_on[2], g_on[3], g_on[4]);
        LogTo("scan.log", line);
    }
}

} // namespace p2a
