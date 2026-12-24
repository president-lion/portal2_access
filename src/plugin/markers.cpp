#include "markers.h"
#include "captions.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "objective.h"
#include "settings.h"
#include "spatial.h"
#include "trace.h"
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unordered_map>
#include <algorithm>
#include <vector>

namespace p2a {

namespace {

enum Kind { PropButton, FuncButton, Core, Door, ScriptDoor };

struct Marker {
    int slot;
    void *e;
    Kind kind;
    int note = 0;    // switches: its note in the F major scale, by its place among the switches near it
    double lag = 0;  // switches: where in the beat it plucks, so several roll one after another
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
// Switches: a guitar pluck each, all heard at once, each on its own note.
const int kMaxSwitches = 6;
struct SwitchVoice {
    SynthCue *cue = nullptr;
    void *e = nullptr; // the switch it plays for
    int note = 0;
};
SwitchVoice g_sw[kMaxSwitches];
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

// Switches (pedestal and wall buttons) in one place get F G A Bb C D E F... in name order: they are
// grouped when within kSwitchGroup of another switch of the group.
const float kSwitchGroup = 700;
const int kScale[] = {65, 67, 69, 70, 72, 74, 76, 77, 79, 81, 82, 84};

bool IsSwitch(Kind k) { return k == PropButton || k == FuncButton; }

void NumberSwitches()
{
    std::vector<Marker *> sw;
    for (auto &m : g_markers)
        if (IsSwitch(m.kind)) sw.push_back(&m);
    std::sort(sw.begin(), sw.end(), [](Marker *a, Marker *b) {
        int c = strcmp(EntName(a->e), EntName(b->e));
        return c != 0 ? c < 0 : a->slot < b->slot;
    });
    size_t n = sw.size();
    std::vector<Vec3> at(n);
    std::vector<int> group(n, -1);
    for (size_t i = 0; i < n; i++)
        if (!EntCentre(sw[i]->e, at[i])) at[i] = {1e9f, 1e9f, 1e9f};
    int groups = 0;
    for (size_t i = 0; i < n; i++) {
        if (group[i] >= 0) continue;
        group[i] = groups;
        std::vector<size_t> todo = {i};
        while (!todo.empty()) {
            size_t a = todo.back();
            todo.pop_back();
            for (size_t b = 0; b < n; b++) {
                if (group[b] >= 0) continue;
                float dx = at[a].x - at[b].x, dy = at[a].y - at[b].y, dz = at[a].z - at[b].z;
                if (dx * dx + dy * dy + dz * dz < kSwitchGroup * kSwitchGroup) {
                    group[b] = groups;
                    todo.push_back(b);
                }
            }
        }
        groups++;
    }
    std::vector<int> count(groups, 0);
    for (size_t i = 0; i < n; i++) {
        int k = count[group[i]]++;
        sw[i]->note = kScale[k % 12];
        sw[i]->lag = (k % 4) * 0.125;
    }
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
    NumberSwitches();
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

float Level(int setting, float dist, float range, float duck = kDuck);

SynthCue *RunningSwitch()
{
    for (auto &v : g_sw)
        if (v.e) return v.cue;
    return nullptr;
}

void StopSwitches()
{
    for (auto &v : g_sw) {
        if (v.e) SynthLoopStop(v.cue);
        v.e = nullptr;
    }
}

// Plays the given switches (nearest first, at most kMaxSwitches), stopping voices no longer wanted.
void PlaySwitches(const std::vector<std::pair<const Marker *, Where>> &want)
{
    for (auto &v : g_sw) {
        if (!v.e) continue;
        bool keep = false;
        for (auto &w : want)
            if (w.first->e == v.e && w.first->note == v.note) keep = true;
        if (!keep) {
            SynthLoopStop(v.cue);
            v.e = nullptr;
        }
    }
    for (auto &w : want) {
        SwitchVoice *voice = nullptr;
        for (auto &v : g_sw)
            if (v.e == w.first->e) voice = &v;
        if (!voice) {
            for (auto &v : g_sw)
                if (!v.e && v.cue) {
                    voice = &v;
                    break;
                }
            if (!voice) continue;
            int n = w.first->note;
            double lag = w.first->lag;
            SynthStep steps[4] = {{lag, n, 0.85f, 0.2}, {lag + 0.5, n, 0.75f, 0.2}, {lag + 1.0, n, 0.85f, 0.2},
                                  {lag + 1.5, n, 0.75f, 0.2}};
            SynthCue *sync = RunningSwitch();
            if (!sync && g_beatOn) sync = g_beat;
            voice->e = w.first->e;
            voice->note = n;
            SynthLevel(voice->cue, Level(settings.interactVolume, w.second.dist, kInteractRange), w.second.pan);
            SynthLoop(voice->cue, steps, 4, kBeatLength, false, sync);
            char line[160];
            _snprintf_s(line, _TRUNCATE, "marker switch: \"%s\" note %d lag %.3f dist %.0f pan %.2f", EntName(w.first->e), n, lag,
                        w.second.dist, w.second.pan);
            LogTo("scan.log", line);
        }
        SynthLevel(voice->cue, Level(settings.interactVolume, w.second.dist, kInteractRange), w.second.pan);
    }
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

float Level(int setting, float dist, float range, float duck)
{
    float v = setting / 100.0f;
    v *= 0.2f + 0.8f * (1 - dist / range);
    if (DialoguePlaying()) v *= duck;
    return v;
}

} // namespace

void MarkersInit()
{
    g_beat = SynthLoad("beat");
    g_door = SynthLoad("door");
    g_reach = SynthLoad("beat");
    for (auto &v : g_sw) v.cue = SynthLoad("guitar");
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
    StopSwitches();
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
        if (!Active(m, st, t) || !EntCentre(m.e, at)) continue;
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
        StopSwitches();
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
    Where bw = {}, dw = {}, rw = {};
    std::vector<std::pair<const Marker *, Where>> switches;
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
                if (toggle != 1 && EntCentre(m.e, at)) {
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
            if (st.wasPickable && !pickable && EntCentre(m.e, at)) {
                Where w = Locate(eye, pitch, yaw, at);
                if (w.dist < 200) {
                    Log1("picked up", m, w);
                    if (g_beatOn == m.e) StopBeat();
                    if (settings.interactSound) ObjectiveBell(w.pan, settings.interactVolume / 100.0f);
                }
            }
            st.wasPickable = pickable;
        }
        if (!Active(m, st, t) || !EntCentre(m.e, at)) continue;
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
            if (w.dist <= kUseRange && w.off <= 60 && (!inReach || w.dist < rw.dist)) {
                inReach = true;
                rw = w;
            }
            if (IsSwitch(m.kind)) {
                if (w.dist < kInteractRange && Heard(m.e, eye, at, w.dist)) switches.push_back({&m, w});
            } else if (w.dist < kInteractRange && Heard(m.e, eye, at, w.dist) && (!beat || w.dist < bw.dist)) {
                beat = &m;
                bw = w;
            }
        }
    }
    if (beat && settings.interactSound) {
        SynthLevel(g_beat, Level(settings.interactVolume, bw.dist, kInteractRange), bw.pan);
        if (!g_beatOn) SynthLoop(g_beat, kBeatSteps, 4, kBeatLength, false, RunningSwitch());
        if (g_beatOn != beat->e) Log1("beat", *beat, bw);
        g_beatOn = beat->e;
        g_beatPan = bw.pan;
    } else if (g_beatOn) {
        SynthLoopStop(g_beat);
        g_beatOn = nullptr;
    }
    std::sort(switches.begin(), switches.end(), [](const std::pair<const Marker *, Where> &a, const std::pair<const Marker *, Where> &b) {
        return a.second.dist < b.second.dist;
    });
    if (switches.size() > kMaxSwitches) switches.resize(kMaxSwitches);
    if (settings.interactSound)
        PlaySwitches(switches);
    else
        StopSwitches();
    // F6 eighths over it all while something can be used from where you stand.
    SynthCue *grid = g_beatOn ? g_beat : RunningSwitch();
    if (inReach && grid && settings.interactSound) {
        SynthLevel(g_reach, Level(settings.interactVolume, rw.dist, kInteractRange) * 0.8f, rw.pan);
        if (!g_reachOn) {
            SynthLoop(g_reach, kReachSteps, 8, kBeatLength, false, grid);
            LogTo("scan.log", "marker in reach");
        }
        g_reachOn = true;
    } else
        StopReach();
    if (door && settings.doorSound) {
        SynthLevel(g_door, Level(settings.doorVolume, dw.dist, kDoorRange, 0.8f), dw.pan);
        if (!g_doorOn) SynthLoop(g_door, kDoorSteps, 2, kDoorLength, false);
        if (g_doorOn != door->e) Log1("door", *door, dw);
        g_doorOn = door->e;
    } else
        StopDoor();
}

} // namespace p2a
