#include "objective.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "speech.h"
#include <ctype.h>
#include "spatial.h"
#include "trace.h"
#include <unordered_set>
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace p2a {

namespace {

SynthCue *g_pad = nullptr;
SynthCue *g_bell = nullptr; // struck with the resolved chord
SynthCue *g_locate = nullptr; // N: an acoustic guitar note at the pad's note and place

// One held note on the look tone's scale: A4 bent by the height of the objective as the look tone is
// bent by where you look (up to an octave at straight up or down). When your look tone matches the
// pad, you are looking right at it. The filter still opens as you get nearer.
const int kAimKey = 69;
bool g_aimOn = false;

std::vector<int> g_conditions; // entity slots of ai_script_conditions, refreshed every few seconds
double g_lastScan = 0;
double g_lastTick = 0;
void *g_current = nullptr; // the condition being followed
char g_lastLogged[128] = "";
double g_lastNearLog = 0;
const float kDegrees = 57.2957795f;

// Story goals the map gives no ai_script_conditions for, only dialogue: from when a scene starts
// (part of its vcd file name, seen playing) until a trigger the player walks into is used up.
struct ScriptedGoal {
    const char *map;
    const char *scene;   // starts it
    const char *trigger; // brush model of the trigger_once that ends it
    Vec3 at;             // where the pad points
    float proximity;
};
const ScriptedGoal kGoals[] = {
    // After the container ride: "I'll meet you up ahead". Out through the hole and down.
    {"sp_a1_intro1", "openingwallhitthree01", "*4", {-1232, 4400, 2800}, 140},
};
char g_map[64] = "";
const char *g_whereWhat = nullptr; // the objective being played, for the Home key
Vec3 g_whereAt = {0, 0, 0};
struct GoalWatch {
    const ScriptedGoal *goal;
    int triggerSlot = -1;
    void *trigger = nullptr;
    std::vector<std::pair<int, void *>> scenes;
    bool armed = false;
};
std::vector<GoalWatch> g_goals;

bool Contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++)
        if (_strnicmp(hay, needle, n) == 0) return true;
    return false;
}

void Scan()
{
    g_conditions.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (e && strcmp(EntClass(e), "ai_script_conditions") == 0) g_conditions.push_back(i);
    }
    for (auto &gd : kGoals) {
        if (_stricmp(g_map, gd.map) != 0) continue;
        GoalWatch *w = nullptr;
        for (auto &x : g_goals)
            if (x.goal == &gd) w = &x;
        if (!w) {
            g_goals.push_back({&gd});
            w = &g_goals.back();
        }
        if (w->trigger && EntAt(w->triggerSlot) == w->trigger && !w->scenes.empty()) continue;
        w->scenes.clear();
        for (int i = 0; i < EntsCount(); i++) {
            void *e = EntAt(i);
            if (!e) continue;
            const char *file = nullptr, *model = nullptr;
            if (EntRead(e, "m_iszSceneFile", file) && file && Contains(file, gd.scene)) w->scenes.push_back({i, e});
            if (!w->armed && strcmp(EntClass(e), "trigger_once") == 0 && EntRead(e, "m_ModelName", model) && model &&
                strcmp(model, gd.trigger) == 0) {
                w->triggerSlot = i;
                w->trigger = e;
            }
        }
    }
}

bool GoalActive(struct Objective &o);

// When the objective is done, the pad resolves: G and B flat give way to A, and the chord becomes
// F major spread over two octaves (F3 A3 C4 F4 A4 C5), held a moment, then let go.
const int kResolved[] = {53, 57, 60, 65, 69, 72};
const int kResolvedCount = 6;
const double kResolveHold = 1.8;
const int kBellKeys[] = {65, 69, 72, 77, 81, 84}; // F4 A4 C5 F5 A5 C6, an octave over the pad
const double kStrum = 0.07;                        // seconds between bell notes, rising
float g_lastPan = 0;
double g_resolveUntil = 0;
int g_currentSlot = -1;

} // namespace

void ObjectiveBell(float pan, float volume)
{
    if (!g_bell) return;
    SynthStep steps[kResolvedCount];
    for (int i = 0; i < kResolvedCount; i++) steps[i] = {i * kStrum, kBellKeys[i], 0.8f, kResolveHold - i * kStrum};
    SynthLevel(g_bell, volume, pan);
    SynthLoop(g_bell, steps, kResolvedCount, kResolveHold, true);
}

namespace {

void ResolvedOff()
{
    for (int i = 0; i < kResolvedCount; i++) SynthNoteOff(g_pad, kResolved[i]);
    g_resolveUntil = 0;
}

void AllOff()
{
    if (g_aimOn) SynthNoteOff(g_pad, kAimKey);
    g_aimOn = false;
    if (g_resolveUntil) ResolvedOff();
}


void Resolve(double t)
{
    // The aim note glides back to A4, which the chord shares, and the rest of F major comes in.
    SynthBend(g_pad, 0);
    for (int j = 0; j < kResolvedCount; j++)
        if (!(g_aimOn && kResolved[j] == kAimKey)) SynthNoteOn(g_pad, kResolved[j], 0.75f);
    g_aimOn = false;
    SynthMacro(g_pad, 0, 1.0f);
    g_resolveUntil = t + kResolveHold;
    ObjectiveBell(g_lastPan, settings.objectiveVolume / 100.0f);
    LogTo("scan.log", "objective: done, resolving");
}

struct Objective {
    void *cond = nullptr;
    int slot = -1;
    void *target = nullptr; // null for a scripted goal: then `at` is where it is
    Vec3 at = {0, 0, 0};
    const char *what = "the objective";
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
    o.what = prox > 0 ? "the place the game wants you" : "where the game wants you to look";
    o.fov = fov;
    return true;
}

// Watches for each goal's scene, whatever else is going on.
void ArmGoals()
{
    for (auto &w : g_goals) {
        if (!w.armed) {
            for (auto &sc : w.scenes) {
                bool playing = false;
                if (EntAt(sc.first) == sc.second && EntRead(sc.second, "m_bIsPlayingBack", playing) && playing) {
                    w.armed = true;
                    LogTo("scan.log", "objective: scripted goal armed");
                }
            }
        }
    }
}

// The exit elevator, in every map built from the standard elevator instance: the trigger_once you
// step into (it closes the doors), found as the one over the ride's trigger_teleport. Armed once the
// trigger that opens the elevator, at the exit grill, has fired and gone; done when you step in.
struct Elevator {
    int slot = -1;
    void *step = nullptr;
    int openSlot = -1;
    void *open = nullptr;
    bool searched = false, armed = false, logged = false;
    Vec3 at = {0, 0, 0};
    int doorSlot = -1; // the chamber's exit door: the test chamber door nearest the elevator
    void *door = nullptr;
} g_elev;

bool EndsWith(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && _stricmp(s + a - b, tail) == 0;
}

void FindElevator()
{
    g_elev.searched = true;
    Vec3 tp;
    bool haveTp = false;
    for (int i = 0; i < EntsCount() && !haveTp; i++) {
        void *e = EntAt(i);
        if (e && !strcmp(EntClass(e), "trigger_teleport") && EndsWith(EntName(e), "elevator_1_player_teleport"))
            haveTp = EntCentre(e, tp);
    }
    if (!haveTp) return;
    float best = 96;
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e || strcmp(EntClass(e), "trigger_once")) continue;
        if (EndsWith(EntName(e), "source_elevator_door_open_trigger")) {
            g_elev.openSlot = i;
            g_elev.open = e;
            continue;
        }
        Vec3 c;
        if (!EntCentre(e, c)) continue;
        float d = sqrtf((c.x - tp.x) * (c.x - tp.x) + (c.y - tp.y) * (c.y - tp.y));
        if (d < best && fabsf(c.z - tp.z) < 160) {
            best = d;
            g_elev.slot = i;
            g_elev.step = e;
            g_elev.at = c;
        }
    }
    float bestDoor = 1500;
    for (int i = 0; g_elev.step && i < EntsCount(); i++) {
        void *e = EntAt(i);
        Vec3 c;
        if (!e || strcmp(EntClass(e), "prop_testchamber_door") || !EntCentre(e, c)) continue;
        float d = sqrtf((c.x - tp.x) * (c.x - tp.x) + (c.y - tp.y) * (c.y - tp.y) + (c.z - tp.z) * (c.z - tp.z));
        if (d < bestDoor) {
            bestDoor = d;
            g_elev.doorSlot = i;
            g_elev.door = e;
        }
    }
    char line[200];
    _snprintf_s(line, _TRUNCATE, "objective: elevator %s at %.0f %.0f %.0f, opener %s, exit door %s", g_elev.step ? "found" : "missing",
                g_elev.at.x, g_elev.at.y, g_elev.at.z, g_elev.open ? "found" : "missing",
                g_elev.door ? EntName(g_elev.door) : "none");
    LogTo("scan.log", line);
}

bool ElevatorActive(Objective &o)
{
    if (!g_elev.searched) FindElevator();
    if (!g_elev.step || EntAt(g_elev.slot) != g_elev.step) return false;
    if (!g_elev.armed) {
        if (g_elev.open && EntAt(g_elev.openSlot) == g_elev.open) return false;
        g_elev.armed = true;
        LogTo("scan.log", "objective: elevator armed");
    }
    o.cond = g_elev.step;
    o.slot = g_elev.slot;
    o.target = nullptr;
    o.at = g_elev.at;
    o.proximity = 40;
    o.fov = 360;
    o.what = "the exit elevator";
    return true;
}

bool HasGun();

// Before the exit grill: the chamber's exit door, once you are in its part of the map; from any
// distance once you have the portal gun (the whole chamber is then the puzzle).
bool ExitDoorActive(Objective &o)
{
    if (!g_elev.door || g_elev.armed || EntAt(g_elev.doorSlot) != g_elev.door) return false;
    Vec3 c, eye;
    if (!EntCentre(g_elev.door, c) || !EntPlayerEye(eye)) return false;
    float dx = c.x - eye.x, dy = c.y - eye.y;
    if (!HasGun() && (dx * dx + dy * dy > 1500.f * 1500.f || fabsf(c.z - eye.z) > 600)) return false;
    o.cond = g_elev.door;
    o.slot = g_elev.doorSlot;
    o.target = nullptr;
    o.at = c;
    o.proximity = 60;
    o.fov = 360;
    o.what = "the exit door";
    return true;
}

// The way on, for any map: the portal gun while you have no gun, else the nearest chamber door you
// have not been through that you can see from here (or, failing one, the exit door when near).
struct Way {
    bool searched = false;
    int gunSlot = -1;
    void *gun = nullptr;
    std::vector<std::pair<int, void *>> doors;
    std::unordered_set<void *> passed;
    double lastPass = 0;
} g_way;

void FindWay()
{
    g_way.searched = true;
    Vec3 eye;
    bool haveEye = EntPlayerEye(eye);
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e) continue;
        const char *c = EntClass(e);
        const char *model = nullptr;
        if (!strcmp(c, "prop_testchamber_door")) {
            g_way.doors.push_back({i, e});
            // A door you start next to (the one you came in by) counts as passed.
            Vec3 d;
            if (haveEye && EntCentre(e, d) && (d.x - eye.x) * (d.x - eye.x) + (d.y - eye.y) * (d.y - eye.y) < 120 * 120)
                g_way.passed.insert(e);
        } else if (!strcmp(c, "prop_dynamic") && EntRead(e, "m_ModelName", model) && model && Contains(model, "prop_portalgun")) {
            g_way.gunSlot = i;
            g_way.gun = e;
        }
    }
    char line[128];
    _snprintf_s(line, _TRUNCATE, "objective: way on: %d doors, portal gun %s", (int)g_way.doors.size(), g_way.gun ? "found" : "none");
    LogTo("scan.log", line);
}

bool HasGun()
{
    void *p = EntAt(1);
    uint32_t h = 0xFFFFFFFF;
    return p && EntRead(p, "m_hActiveWeapon", h) && EntFromHandle(h) != nullptr;
}

bool DoorInSight(const Vec3 &eye, const Vec3 &feet)
{
    for (auto &d : g_way.doors) {
        if (EntAt(d.first) != d.second || g_way.passed.count(d.second)) continue;
        Vec3 c;
        if (!EntCentre(d.second, c)) continue;
        float dx = c.x - eye.x, dy = c.y - eye.y, dz = c.z - eye.z;
        float fx = c.x - feet.x, fy = c.y - feet.y;
        if (fx * fx + fy * fy < 56 * 56 && fabsf(c.z - feet.z) < 120) continue; // being walked through
        if (Heard(d.second, eye, c, sqrtf(dx * dx + dy * dy + dz * dz), kMaskSolid)) return true;
    }
    return false;
}

bool WayActive(Objective &o)
{
    if (!g_way.searched) FindWay();
    Vec3 eye, feet;
    if (!EntPlayerEye(eye) || !EntOrigin(EntAt(1), feet)) return false;
    bool wantGun = g_way.gun && EntAt(g_way.gunSlot) == g_way.gun && !HasGun();
    if (wantGun) {
        Vec3 c;
        float gd = 0;
        if (EntCentre(g_way.gun, c)) {
            float dx = c.x - eye.x, dy = c.y - eye.y, dz = c.z - eye.z;
            gd = sqrtf(dx * dx + dy * dy + dz * dz);
        }
        if (gd > 0 && Heard(g_way.gun, eye, c, gd, kMaskSolid) && !DoorInSight(eye, feet)) {
            o.cond = g_way.gun;
            o.slot = g_way.gunSlot;
            o.target = nullptr;
            o.at = c;
            o.proximity = 60;
            o.fov = 360;
            o.what = "the portal gun";
            return true;
        }
    }
    const std::pair<int, void *> *best = nullptr;
    float bestD = 1e30f;
    Vec3 bestAt = {};
    for (auto &d : g_way.doors) {
        if (EntAt(d.first) != d.second || g_way.passed.count(d.second)) continue;
        Vec3 c;
        if (!EntCentre(d.second, c)) continue;
        float dx = c.x - feet.x, dy = c.y - feet.y, dz = c.z - feet.z;
        if (dx * dx + dy * dy < 56 * 56 && fabsf(dz) < 120) { // walked through it
            g_way.passed.insert(d.second);
            LogTo("scan.log", "objective: way on: door passed");
            continue;
        }
        float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist < bestD && Heard(d.second, eye, c, dist, kMaskSolid)) {
            best = &d;
            bestD = dist;
            bestAt = c;
        }
    }
    double now = Now();
    if (best) g_way.lastPass = now;
    // Just through a door and the next not yet in sight: wait a moment before pointing further.
    if (!best && now - g_way.lastPass < 2.0) return false;
    if (!best && wantGun && EntCentre(g_way.gun, bestAt)) { // no door in sight: still the gun
        o.cond = g_way.gun;
        o.slot = g_way.gunSlot;
        o.target = nullptr;
        o.at = bestAt;
        o.proximity = 60;
        o.fov = 360;
        o.what = "the portal gun";
        return true;
    }
    if (!best) return ExitDoorActive(o);
    o.cond = best->second;
    o.slot = best->first;
    o.target = nullptr;
    o.at = bestAt;
    o.proximity = 60;
    o.fov = 360;
    o.what = "the next door";
    return true;
}

bool StoryGoalActive(Objective &o);

bool GoalActive(Objective &o)
{
    if (StoryGoalActive(o)) return true;
    if (ElevatorActive(o)) return true;
    return WayActive(o);
}

bool StoryGoalActive(Objective &o)
{
    for (auto &w : g_goals) {
        if (!w.trigger || EntAt(w.triggerSlot) != w.trigger || !w.armed) continue;
        o.cond = w.trigger;
        o.slot = w.triggerSlot;
        o.target = nullptr;
        o.at = w.goal->at;
        o.proximity = w.goal->proximity;
        o.fov = 360;
        o.what = "where the story goes next";
        return true;
    }
    return false;
}

} // namespace

void ObjectiveSetMap(const char *map)
{
    strncpy_s(g_map, map ? map : "", _TRUNCATE);
    g_goals.clear();
    g_elev = Elevator();
    g_way = Way();
}

void ObjectiveInit()
{
    g_pad = SynthLoad("objective");
    g_bell = SynthLoad("bell");
    g_locate = SynthLoad("locate");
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
    ArmGoals();
    Objective o;
    bool found = false;
    for (int slot : g_conditions)
        if (Active(slot, o)) {
            found = true;
            break;
        }
    if (!found) found = GoalActive(o);
    Vec3 eye, at = o.at;
    float pitch, yaw;
    if (!found || !EntPlayerEye(eye) || (o.target && !EntOrigin(o.target, at)) || !NavGetAngles(pitch, yaw)) {
        if (g_current) LogTo("scan.log", "objective: none");
        g_whereWhat = nullptr;
        g_current = nullptr;
        g_currentSlot = -1;
        AllOff();
        return;
    }
    g_whereWhat = o.what;
    g_whereAt = at;
    if (o.cond != g_current) {
        g_current = o.cond;
        g_currentSlot = o.slot;
        char line[256];
        _snprintf_s(line, _TRUNCATE, "objective: %s -> %s at %.0f %.0f %.0f, proximity %.0f, fov %.0f", o.target ? EntName(o.cond) : "scripted goal",
                    o.target ? EntName(o.target) : "point", at.x, at.y, at.z, o.proximity, o.fov);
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
    // The height to look at it, on the look tone's scale (look tone bend = -pitch / 89).
    float aimPitch = atan2f(dz, flat) * kDegrees; // degrees up
    float bend = aimPitch / 89.0f;
    SynthBend(g_pad, bend < -1 ? -1 : bend > 1 ? 1 : bend);
    if (!g_aimOn) {
        SynthNoteOn(g_pad, kAimKey, 0.7f);
        g_aimOn = true;
    }
    if (t - g_lastNearLog > 0.5) {
        g_lastNearLog = t;
        char line[160];
        _snprintf_s(line, _TRUNCATE, "objective closeness %.2f dist %.0f off %.0f pan %.2f aim %.0f degrees up", closeness, dist, off,
                    pan, aimPitch);
        LogTo("scan.log", line);
    }
}

void ObjectiveSayWhere()
{
    Vec3 eye;
    float pitch, yaw;
    if (!g_whereWhat || !EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) {
        Speak("No objective right now.");
        return;
    }
    Where w = Locate(eye, pitch, yaw, g_whereAt);
    // Direction by the clock of where you face: 8 sectors.
    float dx = g_whereAt.x - eye.x, dy = g_whereAt.y - eye.y;
    float rel = (yaw - atan2f(dy, dx) * kDegrees); // degrees to the right
    while (rel < 0) rel += 360;
    while (rel >= 360) rel -= 360;
    static const char *dirs[] = {"ahead", "ahead right", "right", "behind right", "behind", "behind left", "left", "ahead left"};
    const char *dir = dirs[(int)((rel + 22.5f) / 45.0f) % 8];
    float metres = w.flat * 0.0254f;
    float up = w.dz * 0.0254f;
    char line[200];
    if (fabsf(up) >= 1.5f)
        _snprintf_s(line, _TRUNCATE, "%s: %.0f metres %s, %.0f metres %s.", g_whereWhat, metres, dir, fabsf(up), up > 0 ? "up" : "down");
    else
        _snprintf_s(line, _TRUNCATE, "%s: %.0f metres %s.", g_whereWhat, metres, dir);
    line[0] = (char)toupper((unsigned char)line[0]);
    Speak(line);
}

void ObjectiveLocate()
{
    Vec3 eye;
    float pitch, yaw;
    if (!g_locate || !g_whereWhat || !EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) {
        Speak("No objective right now.");
        return;
    }
    Where w = Locate(eye, pitch, yaw, g_whereAt);
    float bend = atan2f(w.dz, w.flat) * kDegrees / 89.0f; // the pad's note
    bend = bend < -1 ? -1 : bend > 1 ? 1 : bend;
    // Behind you a little softer, so front and back differ in stereo.
    float level = settings.objectiveVolume / 100.0f * (w.off > 90 ? 0.6f : 1.0f);
    SynthBend(g_locate, bend);
    SynthLevel(g_locate, level, w.pan);
    const SynthStep step[] = {{0, kAimKey, 0.9f, 1.2}};
    SynthLoop(g_locate, step, 1, 1.5, true);
    char line[128];
    _snprintf_s(line, _TRUNCATE, "objective locate: %s, pan %.2f, %.0f degrees up, %.0f off", g_whereWhat, w.pan,
                atan2f(w.dz, w.flat) * kDegrees, w.off);
    LogTo("scan.log", line);
}

} // namespace p2a
