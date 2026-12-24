#include "markers.h"
#include "captions.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "objective.h"
#include "settings.h"
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unordered_map>
#include <vector>

namespace p2a {

namespace {

enum Kind { PropButton, FuncButton, Core, Door, ScriptDoor };

struct Marker {
    int slot;
    void *e;
    Kind kind;
};

// Doors the story asks you through that are not chamber doors: marked from when a scene starts (a
// vcd's file name, checked while it plays) until the door opens.
struct ScriptedDoor {
    const char *map;
    const char *door;  // func_door targetname
    const char *scene; // part of the scene file name
};
const ScriptedDoor kScripted[] = {
    {"sp_a1_intro1", "container_entry_door", "openinghello01"}, // Wheatley: "Hello?" at the vault door
};

struct State {
    double quietUntil = 0; // used: silent until then
    bool done = false;     // a door walked through stays done for the level
    bool wasPickable = false;
    bool armed = false; // a scripted door whose scene has started
};

SynthCue *g_beat = nullptr, *g_door = nullptr;
SynthCue *g_reach = nullptr; // F6 eighths over the beat while something can be used from where you stand
bool g_reachOn = false;
char g_map[64] = "";
struct SceneWatch {
    int slot;
    void *e;
    void *door;
};
std::vector<SceneWatch> g_scenes;
std::vector<Marker> g_markers;
std::unordered_map<void *, State> g_state;
double g_lastScan = 0, g_lastTick = 0, g_lastBind = -10;
int g_useVk = 'E';
void *g_beatOn = nullptr, *g_doorOn = nullptr;
float g_beatPan = 0;
const float kDegrees = 57.2957795f;
const float kUseRange = 120;      // units from the eye
const float kInteractRange = 1000; // about 25 m
const float kDoorRange = 1200;     // about 30 m
const float kDuck = 0.45f;         // level while dialogue is on screen

const SynthStep kBeatSteps[] = {{0.0, 65, 0.8f, 0.1}, {0.5, 77, 0.8f, 0.1}, {1.0, 65, 0.8f, 0.1}, {1.5, 77, 0.8f, 0.1}};
const SynthStep kDoorSteps[] = {{0.0, 72, 0.75f, 0.06}, {0.16, 72, 0.6f, 0.06}};
const SynthStep kReachSteps[] = {{0.0, 89, 0.5f, 0.05},  {0.25, 89, 0.4f, 0.05}, {0.5, 89, 0.5f, 0.05},
                                  {0.75, 89, 0.4f, 0.05}, {1.0, 89, 0.5f, 0.05},  {1.25, 89, 0.4f, 0.05},
                                  {1.5, 89, 0.5f, 0.05},  {1.75, 89, 0.4f, 0.05}};
const double kBeatLength = 2.0; // 120 BPM, a note a beat
const double kDoorLength = 1.0;

bool Contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++)
        if (_strnicmp(hay, needle, n) == 0) return true;
    return false;
}

void Scan()
{
    g_markers.clear();
    g_scenes.clear();
    for (auto &sd : kScripted) {
        if (_stricmp(g_map, sd.map) != 0) continue;
        void *door = EntFindByName(sd.door);
        if (!door) continue;
        for (int i = 0; i < EntsCount(); i++) {
            if (EntAt(i) == door) g_markers.push_back({i, door, ScriptDoor});
        }
        for (int i = 0; i < EntsCount(); i++) {
            void *e = EntAt(i);
            if (!e) continue;
            const char *file = nullptr;
            if (!EntRead(e, "m_iszSceneFile", file) || !file) continue;
            if (Contains(file, sd.scene)) g_scenes.push_back({i, e, door});
        }
    }
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e) continue;
        const char *c = EntClass(e);
        if (!strcmp(c, "prop_button") || !strcmp(c, "prop_under_button"))
            g_markers.push_back({i, e, PropButton});
        else if (!strcmp(c, "func_button"))
            g_markers.push_back({i, e, FuncButton});
        else if (!strcmp(c, "npc_personality_core"))
            g_markers.push_back({i, e, Core});
        else if (!strcmp(c, "prop_testchamber_door"))
            g_markers.push_back({i, e, Door});
    }
}

// The middle of its bounds, in the world.
bool Centre(void *e, Vec3 &out)
{
    Vec3 o, mn = {0, 0, 0}, mx = {0, 0, 0};
    if (!EntOrigin(e, o)) return false;
    EntRead(e, "m_vecMins", mn);
    EntRead(e, "m_vecMaxs", mx);
    out = {o.x + (mn.x + mx.x) / 2, o.y + (mn.y + mx.y) / 2, o.z + (mn.z + mx.z) / 2};
    return true;
}

bool Pickable(void *e)
{
    bool enabled = false, picked = true;
    EntRead(e, "m_bPickupEnabled", enabled);
    EntRead(e, "m_bHasBeenPickedUp", picked);
    return enabled && !picked;
}

bool Active(const Marker &m, State &st, double t)
{
    if (EntAt(m.slot) != m.e) return false;
    if (t < st.quietUntil || st.done) return false;
    bool locked = false;
    switch (m.kind) {
    case PropButton:
        EntRead(m.e, "m_bLocked", locked);
        return !locked;
    case FuncButton: {
        int flags = 0;
        EntRead(m.e, "m_spawnflags", flags);
        EntRead(m.e, "m_bLocked", locked);
        return (flags & 1024) && !locked; // 1024: use activates
    }
    case Core:
        return Pickable(m.e);
    case Door: {
        bool open = false;
        EntRead(m.e, "m_bIsOpen", open);
        return open;
    }
    case ScriptDoor: {
        int toggle = 1;
        EntRead(m.e, "m_toggle_state", toggle);
        return st.armed && toggle == 1; // TS_AT_BOTTOM: closed
    }
    }
    return false;
}

struct Where {
    float dist, flat, dz, off, pan;
};

Where Locate(const Vec3 &eye, float pitch, float yaw, const Vec3 &at)
{
    Where w;
    float dx = at.x - eye.x, dy = at.y - eye.y, dz = at.z - eye.z;
    w.flat = sqrtf(dx * dx + dy * dy);
    w.dist = sqrtf(dx * dx + dy * dy + dz * dz);
    w.dz = dz;
    float cp = cosf(-pitch / kDegrees), sp = sinf(-pitch / kDegrees);
    float vx = cp * cosf(yaw / kDegrees), vy = cp * sinf(yaw / kDegrees), vz = sp;
    float dot = w.dist > 0.01f ? (vx * dx + vy * dy + vz * dz) / w.dist : 1;
    w.off = acosf(dot < -1 ? -1 : dot > 1 ? 1 : dot) * kDegrees;
    float rel = (atan2f(dy, dx) * kDegrees - yaw) / kDegrees;
    w.pan = w.flat > 1 ? -sinf(rel) : 0;
    return w;
}

void StopReach()
{
    if (g_reachOn) SynthLoopStop(g_reach);
    g_reachOn = false;
}

void StopBeat()
{
    if (g_beatOn) SynthLoopStop(g_beat);
    g_beatOn = nullptr;
    StopReach();
}

void StopDoor()
{
    if (g_doorOn) SynthLoopStop(g_door);
    g_doorOn = nullptr;
}

void Log1(const char *what, const Marker &m, const Where &w)
{
    char line[200];
    _snprintf_s(line, _TRUNCATE, "marker %s: %s \"%s\" dist %.0f pan %.2f", what, EntClass(m.e), EntName(m.e), w.dist, w.pan);
    LogTo("scan.log", line);
}

float Level(int setting, float dist, float range)
{
    float v = setting / 100.0f;
    v *= 0.2f + 0.8f * (1 - dist / range);
    if (DialoguePlaying()) v *= kDuck;
    return v;
}

} // namespace

void MarkersInit()
{
    g_beat = SynthLoad("beat");
    g_door = SynthLoad("door");
    g_reach = SynthLoad("beat");
}

void MarkersSetMap(const char *map) { strncpy_s(g_map, map ? map : "", _TRUNCATE); }

void MarkersLevelStart()
{
    g_lastScan = 0;
    g_state.clear();
}

void MarkersLevelEnd()
{
    StopBeat();
    StopDoor();
    g_markers.clear();
    g_state.clear();
}

void MarkersKey(int vk)
{
    if (vk == g_useVk) LogTo("scan.log", "marker use key");
    if (vk != g_useVk || !NavInLevel() || GameUIVisible() || !EntsReady()) return;
    Vec3 eye, at;
    float pitch, yaw;
    if (!EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) return;
    double t = Now();
    const Marker *best = nullptr;
    Where bw = {};
    for (auto &m : g_markers) {
        if (m.kind == Door) continue;
        State &st = g_state[m.e];
        if (!Active(m, st, t) || !Centre(m.e, at)) continue;
        Where w = Locate(eye, pitch, yaw, at);
        if (w.dist > kUseRange || w.off > 60) continue;
        if (!best || w.off < bw.off) {
            best = &m;
            bw = w;
        }
    }
    if (!best) {
        LogTo("scan.log", "marker use: nothing in reach");
        return;
    }
    State &st = g_state[best->e];
    float reset = 1;
    if (best->kind == PropButton) EntRead(best->e, "m_flDelayBeforeReset", reset);
    st.quietUntil = t + (reset > 1 ? reset : 1) + 0.5;
    if (g_beatOn == best->e) StopBeat();
    Log1("used", *best, bw);
    if (settings.interactSound) ObjectiveBell(bw.pan, settings.interactVolume / 100.0f);
}

void MarkersTick()
{
    if (!g_beat || !g_door || !EntsReady()) return;
    double t = Now();
    if (t - g_lastBind > 3) {
        g_lastBind = t;
        int vk = NavBoundKey("+use");
        if (vk) g_useVk = vk;
    }
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
    if (!NavInLevel() || GameUIVisible()) {
        StopBeat();
        StopDoor();
        return;
    }
    if (t - g_lastScan > 2.0) {
        g_lastScan = t;
        Scan();
    }
    Vec3 eye, at;
    float pitch, yaw;
    if (!EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) return;
    const Marker *beat = nullptr, *door = nullptr;
    bool inReach = false;
    Where bw = {}, dw = {};
    for (auto &m : g_markers) {
        State &st = g_state[m.e];
        if (EntAt(m.slot) != m.e) continue;
        if (m.kind == ScriptDoor) {
            if (!st.armed) {
                for (auto &sc : g_scenes) {
                    bool playing = false;
                    if (sc.door == m.e && EntAt(sc.slot) == sc.e && EntRead(sc.e, "m_bIsPlayingBack", playing) && playing) {
                        st.armed = true;
                        LogTo("scan.log", "marker scripted door armed");
                    }
                }
            } else if (!st.done) {
                int toggle = 1;
                EntRead(m.e, "m_toggle_state", toggle);
                if (toggle != 1 && Centre(m.e, at)) {
                    Where w = Locate(eye, pitch, yaw, at);
                    st.done = true;
                    Log1("scripted door opened", m, w);
                    if (g_doorOn == m.e) StopDoor();
                    if (settings.doorSound) ObjectiveBell(w.pan, settings.doorVolume / 100.0f);
                    continue;
                }
            }
        }
        if (m.kind == Core) {
            // Picked up: that was the interaction.
            bool pickable = Pickable(m.e);
            if (st.wasPickable && !pickable && Centre(m.e, at)) {
                Where w = Locate(eye, pitch, yaw, at);
                if (w.dist < 200) {
                    Log1("picked up", m, w);
                    if (g_beatOn == m.e) StopBeat();
                    if (settings.interactSound) ObjectiveBell(w.pan, settings.interactVolume / 100.0f);
                }
            }
            st.wasPickable = pickable;
        }
        if (!Active(m, st, t) || !Centre(m.e, at)) continue;
        Where w = Locate(eye, pitch, yaw, at);
        if (m.kind == ScriptDoor) {
            if (!door || w.dist < dw.dist) { // a story door: any distance
                door = &m;
                dw = w;
            }
        } else if (m.kind == Door) {
            // Walked through: within a step of its middle, at about its height.
            if (w.flat < 56 && fabsf(w.dz) < 120) {
                st.done = true;
                Log1("door passed", m, w);
                if (g_doorOn == m.e) StopDoor();
                if (settings.doorSound) ObjectiveBell(w.pan, settings.doorVolume / 100.0f);
                continue;
            }
            if (w.dist < kDoorRange && (!door || w.dist < dw.dist)) {
                door = &m;
                dw = w;
            }
        } else {
            if (w.dist <= kUseRange && w.off <= 60) inReach = true;
            if (w.dist < kInteractRange && (!beat || w.dist < bw.dist)) {
                beat = &m;
                bw = w;
            }
        }
    }
    if (beat && settings.interactSound) {
        SynthLevel(g_beat, Level(settings.interactVolume, bw.dist, kInteractRange), bw.pan);
        if (!g_beatOn) SynthLoop(g_beat, kBeatSteps, 4, kBeatLength, false);
        if (g_beatOn != beat->e) Log1("beat", *beat, bw);
        g_beatOn = beat->e;
        g_beatPan = bw.pan;
        if (inReach) {
            SynthLevel(g_reach, Level(settings.interactVolume, bw.dist, kInteractRange) * 0.8f, bw.pan);
            if (!g_reachOn) {
                SynthLoop(g_reach, kReachSteps, 8, kBeatLength, false, g_beat);
                LogTo("scan.log", "marker in reach");
            }
            g_reachOn = true;
        } else
            StopReach();
    } else
        StopBeat();
    if (door && settings.doorSound) {
        SynthLevel(g_door, Level(settings.doorVolume, dw.dist, kDoorRange), dw.pan);
        if (!g_doorOn) SynthLoop(g_door, kDoorSteps, 2, kDoorLength, false);
        if (g_doorOn != door->e) Log1("door", *door, dw);
        g_doorOn = door->e;
    } else
        StopDoor();
}

} // namespace p2a
