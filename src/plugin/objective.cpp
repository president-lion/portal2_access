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
#include "things.h"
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
SynthCue *g_lock = nullptr;   // tutorial: an electrical buzz while the gun points at the portal spot
bool g_lockOn = false;

// Places to go: a chord that builds up as you get nearer, lowest first, with the note each layer
// comes in at (0 far, 1 there). A note leaves a little below where it came in, so standing on a
// threshold does not flicker it.
const int kKeys[] = {53, 60, 67, 70, 72}; // F3 C4 G4 Bb4 C5
const float kIn[] = {0.0f, 0.25f, 0.5f, 0.72f, 0.92f};
const float kHysteresis = 0.04f;
const int kLayers = 5;
bool g_on[kLayers] = {};
// Places to aim a portal at (tutorial maps): one held note on the look tone's scale, A4 bent by the
// height of the spot as the look tone is bent by where you look. When your look tone matches the
// pad, you are looking right at it. The filter still opens as you get nearer.
const int kAimKey = 69;
bool g_aimOn = false;
bool g_aimGoal = false; // the goal being played is a spot to aim at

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

void ChordOff()
{
    for (int i = 0; i < kLayers; i++)
        if (g_on[i]) {
            SynthNoteOff(g_pad, kKeys[i]);
            g_on[i] = false;
        }
}

void AimOff()
{
    if (g_aimOn) SynthNoteOff(g_pad, kAimKey);
    g_aimOn = false;
    SynthBend(g_pad, 0);
}

void LockOff()
{
    if (g_lockOn && g_lock) SynthNoteOff(g_lock, kAimKey);
    g_lockOn = false;
}

void AllOff()
{
    ChordOff();
    AimOff();
    LockOff();
    if (g_resolveUntil) ResolvedOff();
}


void Resolve(double t)
{
    // Notes F major shares with what is sounding stay on (the aim note glides back to A4); the rest
    // are let go as F major comes in.
    bool sounding[128] = {};
    for (int i = 0; i < kLayers; i++) {
        if (g_on[i]) sounding[kKeys[i]] = true;
        g_on[i] = false;
    }
    if (g_aimOn) sounding[kAimKey] = true;
    g_aimOn = false;
    SynthBend(g_pad, 0);
    for (int i = 0; i < kLayers; i++) {
        bool shared = false;
        for (int j = 0; j < kResolvedCount; j++) shared |= kKeys[i] == kResolved[j];
        if (sounding[kKeys[i]] && !shared) SynthNoteOff(g_pad, kKeys[i]);
    }
    for (int j = 0; j < kResolvedCount; j++)
        if (!sounding[kResolved[j]]) SynthNoteOn(g_pad, kResolved[j], 0.75f);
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
    bool aim = false; // a spot to aim a portal at: the pad plays the height to look at
    float proximity = 0; // units; 0 when only the view counts
    float fov = 360;     // degrees
};

// Things the audit found the way-on and the conditions should leave alone, per map: conditions the
// game uses for flavour lines (following them leads you to a live turret or nowhere), and chamber
// doors that never open.
struct Ignore {
    const char *map, *name;
};
const Ignore kIgnore[] = {
    {"sp_a2_trust_fling", "catapulted_turret_aisc"},
    {"sp_a2_ricochet", "robo_rubble_scrape_aisc"},
    {"sp_a2_laser_relays", "door_0-testchamber_door"},
    {"sp_a2_column_blocker", "testchamber_door"},
    {"sp_a1_intro3", "door_2"},
    {"sp_a2_bts1", "pre_solved_chamber-door_1-testchamber_door"},
    {"sp_a4_laser_platform", "tb_catch_inner_door"},
    {"sp_a2_bts4", "conveyor_turret_aisc"},
    {"sp_a2_bts4", "player_looking_at_potato_plant_aisc"},
    {"sp_a2_bts4", "player_NOT_looking_at_potato_plant_aisc"},
    {"sp_a2_bts5", "enable_crusherkill_conditions"},
    {"sp_a2_bts5", "disable_crusherkill_conditions"},
    {"sp_a2_core", "entry_door_swap_aisc"},
    {"sp_a2_core", "stalemate_door_swap_aisc"},
    // Unnamed doors that never open, by position ("@x y z", within 40 units).
    {"sp_a4_intro", "@96 1008 0"},
    {"sp_a4_finale1", "@-3856 -7680 128"},
    {"sp_a4_laser_platform", "@3632 -608 -232"},
    {"sp_a4_laser_platform", "@3472 -916 -2512"},
    {"sp_a4_speed_tb_catch", "@-464 1872 -192"},
};

bool Ignored(void *e)
{
    for (auto &ig : kIgnore) {
        if (_stricmp(g_map, ig.map)) continue;
        if (ig.name[0] == '@') {
            Vec3 p, o;
            if (sscanf_s(ig.name + 1, "%f %f %f", &p.x, &p.y, &p.z) == 3 && EntOrigin(e, o)) {
                float dx = o.x - p.x, dy = o.y - p.y, dz = o.z - p.z;
                if (dx * dx + dy * dy + dz * dz < 40 * 40) return true;
            }
        } else if (!_stricmp(EntName(e), ig.name))
            return true;
    }
    return false;
}

bool Active(int slot, Objective &o)
{
    void *e = EntAt(slot);
    if (!e || strcmp(EntClass(e), "ai_script_conditions") != 0 || Ignored(e)) return false;
    bool disabled = true;
    if (!EntRead(e, "m_fDisabled", disabled) || disabled) return false;
    float prox = 0, fov = 360;
    EntRead(e, "m_flPlayerTargetProximity", prox);
    EntRead(e, "m_flPlayerTargetFOV", fov);
    if (prox <= 0 && fov >= 360) return false; // no test of the player against a target
    // A negative FOV means the game waits for you NOT to look (ai_scriptconditions IsInFOV): no
    // place to point at.
    if (fov < 0) return false;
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
    bool multi = false, done = false; // act 4: the step-in is a trigger_multiple that stays; done once stood in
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
    float best = 96, bestOpen = 1e30f;
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e || strcmp(EntClass(e), "trigger_once")) continue;
        Vec3 c;
        if (!EntCentre(e, c)) continue;
        float d = sqrtf((c.x - tp.x) * (c.x - tp.x) + (c.y - tp.y) * (c.y - tp.y));
        // Most maps have two: the arrival elevator's (gone as soon as you arrive) and the exit's.
        if (EndsWith(EntName(e), "source_elevator_door_open_trigger")) {
            float d3 = d * d + (c.z - tp.z) * (c.z - tp.z);
            if (d3 < bestOpen) {
                bestOpen = d3;
                g_elev.openSlot = i;
                g_elev.open = e;
            }
            continue;
        }
        if (d < best && fabsf(c.z - tp.z) < 160) {
            best = d;
            g_elev.slot = i;
            g_elev.step = e;
            g_elev.at = c;
        }
    }
    // Act 4 elevators start the ride from an unnamed trigger_multiple over the teleport (it sets the
    // logic_branch "...in_elevator"), with no trigger_once.
    for (int i = 0; !g_elev.step && i < EntsCount(); i++) {
        void *e = EntAt(i);
        Vec3 c;
        if (!e || strcmp(EntClass(e), "trigger_multiple") || !EntCentre(e, c)) continue;
        float d = sqrtf((c.x - tp.x) * (c.x - tp.x) + (c.y - tp.y) * (c.y - tp.y));
        if (d < 64 && fabsf(c.z - tp.z) < 200) {
            g_elev.slot = i;
            g_elev.step = e;
            g_elev.at = c;
            g_elev.multi = true;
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

bool InBox(void *e, const Vec3 &feet);

bool ElevatorActive(Objective &o)
{
    if (!g_elev.searched) FindElevator();
    if (!g_elev.step || EntAt(g_elev.slot) != g_elev.step || g_elev.done) return false;
    if (g_elev.multi) {
        Vec3 feet;
        void *pl = EntAt(1);
        if (pl && EntOrigin(pl, feet) && InBox(g_elev.step, feet)) {
            g_elev.done = true;
            LogTo("scan.log", "objective: in the exit elevator");
            return false;
        }
    }
    if (!g_elev.armed) {
        if (g_elev.open && EntAt(g_elev.openSlot) == g_elev.open) return false;
        g_elev.armed = true;
        LogTo("scan.log", "objective: elevator armed");
    }
    o.cond = g_elev.step;
    o.slot = g_elev.multi ? -4 : g_elev.slot;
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
            if (Ignored(e)) continue;
            g_way.doors.push_back({i, e});
            // A door you start next to (the one you came in by) counts as passed.
            Vec3 d;
            if (haveEye && EntCentre(e, d) && (d.x - eye.x) * (d.x - eye.x) + (d.y - eye.y) * (d.y - eye.y) < 200 * 200)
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

// ---- Tutorial maps: the first portal gun chambers, where the pad also shows where to put a portal.
// Mike asked for this for the first few gun maps only; later maps give no portal spots.
const char *const kTutorialMaps[] = {"sp_a1_intro3", "sp_a1_intro4", "sp_a1_intro5", "sp_a1_intro6"};
struct Tutorial {
    bool searched = false, on = false;
    std::vector<std::pair<int, void *>> helpers, portals;
    double lastSweep = -10;
    bool haveSpot = false;
    Vec3 spot = {0, 0, 0}, spotNormal = {0, 0, 0};
    bool reachedDest = false; // came out where a TutorialDest leads: walk on until its trigger fires
} g_tut;

bool IsTutorialMap()
{
    for (auto m : kTutorialMaps)
        if (_stricmp(g_map, m) == 0) return true;
    return false;
}

void FindTutorial()
{
    g_tut.searched = true;
    g_tut.on = IsTutorialMap();
    if (!g_tut.on) return;
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e) continue;
        if (!strcmp(EntClass(e), "info_placement_helper")) g_tut.helpers.push_back({i, e});
    }
    char line[96];
    _snprintf_s(line, _TRUNCATE, "objective: tutorial map, %d placement helpers", (int)g_tut.helpers.size());
    LogTo("scan.log", line);
}

void TutPortals()
{
    g_tut.portals.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (e && !strcmp(EntClass(e), "prop_portal")) g_tut.portals.push_back({i, e});
    }
}

bool PortalOpen(void *p)
{
    bool a = false;
    return EntRead(p, "m_bActivated", a) && a;
}

bool FiredByPlayer(void *p)
{
    uint32_t h = 0xFFFFFFFF;
    return EntRead(p, "m_hFiredByPlayer", h) && EntFromHandle(h) == EntAt(1);
}

// Walk into it from where you stand: a wall portal you fit through from the floor in front of it,
// or a floor portal at or below you, with nothing solid in the way and floor all along the path
// (stepping or dropping down is fine, climbing more than a step is not). `minUp`/`maxUp`: how high
// the middle of a wall portal may sit above the floor in front of it.
bool WalkIn(const Vec3 &feet, const Vec3 &centre, const Vec3 &normal, float range, float minUp = 16, float maxUp = 90)
{
    float dx = centre.x - feet.x, dy = centre.y - feet.y;
    if (dx * dx + dy * dy > range * range) return false;
    bool floorPortal = normal.z > 0.7f;
    if (!floorPortal && fabsf(normal.z) >= 0.5f) return false;
    if (floorPortal && centre.z - feet.z > 8) return false;
    Vec3 to = floorPortal ? centre : Vec3{centre.x + normal.x * 40, centre.y + normal.y * 40, centre.z};
    float fx = to.x - feet.x, fy = to.y - feet.y, len = sqrtf(fx * fx + fy * fy);
    int steps = (int)(len / 24) + 1;
    float floorZ = feet.z;
    for (int i = 1; i <= steps; i++) {
        float k = (float)i / steps;
        Vec3 a = {feet.x + fx * k, feet.y + fy * k, floorZ + 40}, b = {a.x, a.y, floorZ - 300};
        TraceHit g;
        if (!TraceLine(a, b, kMaskPlayerSolid, nullptr, g)) return true;
        if (g.fraction >= 1 || g.startSolid) return false; // a pit, or a wall in the way
        float z = g.end.z;
        if (z > floorZ + 18) return false; // a climb
        floorZ = z;
    }
    if (floorPortal) return true;
    float up = centre.z - floorZ;
    return up >= minUp && up <= maxUp;
}

Vec3 PortalNormal(void *p)
{
    Vec3 a = {0, 0, 0};
    EntRead(p, "m_angAbsRotation", a);
    float cp = cosf(a.x / kDegrees);
    return {cp * cosf(a.y / kDegrees), cp * sinf(a.y / kDegrees), -sinf(a.x / kDegrees)};
}

// The nearest wall you could walk into a portal on: a sweep around and a little below eye level for
// portalable wall hits at walking height that you can reach.
bool SweepWalkSpot(const Vec3 &eye, const Vec3 &feet, Vec3 &out, Vec3 &outNormal)
{
    bool found = false;
    float best = 1e30f;
    for (float p = -15; p <= 40; p += 2.5f) {
        for (float y = 0; y < 360; y += 5) {
            float cp = cosf(-p / kDegrees), sp = sinf(-p / kDegrees);
            Vec3 end = {eye.x + cp * cosf(y / kDegrees) * 1500, eye.y + cp * sinf(y / kDegrees) * 1500, eye.z + sp * 1500};
            TraceHit h;
            if (!TraceLine(eye, end, kMaskShotPortal, nullptr, h) || h.fraction >= 1) continue;
            if (h.entity != EntAt(0) || (h.surfaceFlags & 0x24) || (h.contents & 0x2)) continue;
            if (fabsf(h.normal.z) > 0.5f) continue;
            // A portal is about 112 units tall: its middle sits at least 56 above the floor there.
            Vec3 c = {h.end.x, h.end.y, h.end.z};
            // The portal centres on the hit: aim for one you fit through standing.
            if (!WalkIn(feet, c, h.normal, 1200, 45, 75)) continue;
            if (!PortalFits(c, h.normal)) continue; // a whole portal has to fit, or the shot fails
            float dx = c.x - feet.x, dy = c.y - feet.y, d = dx * dx + dy * dy;
            if (d < best) {
                best = d;
                out = c;
                outNormal = h.normal;
                found = true;
            }
        }
    }
    return found;
}

// Tutorial stages where you stand by a fixed orange portal and need to come out somewhere you cannot
// walk to: put your blue on a wall there, then step into the orange. Active while the map's marker
// trigger for having arrived there still exists.
struct TutorialDest {
    const char *map;
    const char *arrived; // brush model of the trigger_once you touch on arriving
    Vec3 at;             // the floor to come out on
    float radius;
};
const TutorialDest kTutDest[] = {
    {"sp_a1_intro3", "*19", {-430, 2010, -128}, 190}, // from the exit ledge up into the observation room
};

void *FindByModel(const char *model, int &slot)
{
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        const char *m = nullptr;
        if (e && EntRead(e, "m_ModelName", m) && m && !strcmp(m, model)) {
            slot = i;
            return e;
        }
    }
    return nullptr;
}

// Where you would stand coming out of a portal on this wall spot: 40 out, on the floor below.
bool ExitFloor(const Vec3 &spot, const Vec3 &n, Vec3 &floor)
{
    Vec3 a = {spot.x + n.x * 40, spot.y + n.y * 40, spot.z}, b = {a.x, a.y, spot.z - 150};
    TraceHit h;
    if (!TraceLine(a, b, kMaskPlayerSolid, nullptr, h) || h.fraction >= 1 || h.startSolid) return false;
    floor = h.end;
    float up = spot.z - floor.z;
    if (up < 40 || up > 80) return false;
    // Room to come out: a standing player's box clear just in front of the hole and a step further.
    Vec3 half = {16, 16, 36};
    for (float out : {20.f, 44.f}) {
        Vec3 a = {spot.x + n.x * out, spot.y + n.y * out, floor.z + 38};
        TraceHit b;
        if (TraceBox(a, a, half, kMaskPlayerSolid, b) && (b.startSolid || b.fraction < 1)) return false;
    }
    return true;
}

// A wall you can see from your eye, that takes a whole portal, whose exit floor is near `dest`.
bool SweepDestSpot(const Vec3 &eye, const Vec3 &dest, float radius, Vec3 &out, Vec3 &outN)
{
    bool found = false;
    float best = 1e30f;
    for (float p = -30; p <= 30; p += 2.5f)
        for (float y = 0; y < 360; y += 2.5f) {
            float cp = cosf(-p / kDegrees), sp = sinf(-p / kDegrees);
            Vec3 end = {eye.x + cp * cosf(y / kDegrees) * 4000, eye.y + cp * sinf(y / kDegrees) * 4000, eye.z + sp * 4000};
            TraceHit h;
            if (!TraceLine(eye, end, kMaskShotPortal, nullptr, h) || h.fraction >= 1) continue;
            if (h.entity != EntAt(0) || (h.surfaceFlags & 0x24) || (h.contents & 0x2) || fabsf(h.normal.z) > 0.5f) continue;
            Vec3 f;
            if (!ExitFloor(h.end, h.normal, f)) continue;
            float dx = f.x - dest.x, dy = f.y - dest.y, d = dx * dx + dy * dy;
            if (d > radius * radius || fabsf(f.z - dest.z) > 120 || d >= best) continue;
            if (!PortalFits(h.end, h.normal)) continue;
            best = d;
            out = h.end;
            outN = h.normal;
            found = true;
        }
    return found;
}

bool TutorialActive(Objective &o)
{
    if (!g_tut.searched) FindTutorial();
    if (!g_tut.on) return false;
    Vec3 eye, feet;
    void *player = EntAt(1);
    if (!player || !EntPlayerEye(eye) || !EntOrigin(player, feet)) return false;
    uint32_t wh = 0xFFFFFFFF;
    void *gun = EntRead(player, "m_hActiveWeapon", wh) ? EntFromHandle(wh) : nullptr;
    if (!gun || strcmp(EntClass(gun), "weapon_portalgun") != 0) return false;
    TutPortals();
    // 1. A spot the map marks for a portal, with no portal of yours on it yet, in this area.
    for (auto &hp : g_tut.helpers) {
        if (EntAt(hp.first) != hp.second) continue;
        Vec3 c;
        if (!EntOrigin(hp.second, c)) continue;
        bool taken = false;
        for (auto &p : g_tut.portals) {
            Vec3 pc;
            if (EntAt(p.first) != p.second || !PortalOpen(p.second) || !FiredByPlayer(p.second) || !EntOrigin(p.second, pc)) continue;
            float dx = pc.x - c.x, dy = pc.y - c.y, dz = pc.z - c.z;
            if (dx * dx + dy * dy + dz * dz < 80 * 80) taken = true;
        }
        float dx = c.x - eye.x, dy = c.y - eye.y, dz = c.z - eye.z;
        if (taken || !Heard(hp.second, eye, c, sqrtf(dx * dx + dy * dy + dz * dz), kMaskVisible)) continue;
        o.cond = hp.second;
        o.slot = hp.first;
        o.target = nullptr;
        o.at = c;
        o.proximity = 60;
        o.fov = 360;
        o.what = "where to put a portal";
        o.aim = true;
        return true;
    }
    // 2. A fixed orange portal open but out of your reach, and a gun that fires blue only.
    bool canOrange = false;
    EntRead(gun, "m_bCanFirePortal2", canOrange);
    if (canOrange) return false;
    // 1b. Standing by an open fixed orange you can walk into, with somewhere to come out on the far side.
    for (auto &td : kTutDest) {
        if (_stricmp(td.map, g_map)) continue;
        int aslot = -1;
        void *arrived = FindByModel(td.arrived, aslot);
        if (!arrived) continue;
        float rx = feet.x - td.at.x, ry = feet.y - td.at.y;
        if (!g_tut.reachedDest && rx * rx + ry * ry < td.radius * td.radius && fabsf(feet.z - td.at.z) < 64) {
            g_tut.reachedDest = true;
            LogTo("scan.log", "objective: tutorial stage reached, way on until the next room");
        }
        if (g_tut.reachedDest) return false; // from here the way on leads
        void *orangeNear = nullptr;
        int orangeSlot = -1;
        Vec3 oc = {0, 0, 0};
        for (auto &p : g_tut.portals) {
            bool orange = false;
            EntRead(p.second, "m_bIsPortal2", orange);
            Vec3 c;
            if (EntAt(p.first) != p.second || !orange || !PortalOpen(p.second) || FiredByPlayer(p.second) || !EntOrigin(p.second, c)) continue;
            if (WalkIn(feet, c, PortalNormal(p.second), 400)) {
                orangeNear = p.second;
                orangeSlot = p.first;
                oc = c;
            }
        }
        if (!orangeNear) continue;
        // Your blue already comes out there: into the orange.
        for (auto &p : g_tut.portals) {
            bool orange = true;
            EntRead(p.second, "m_bIsPortal2", orange);
            Vec3 c, f;
            if (EntAt(p.first) != p.second || orange || !PortalOpen(p.second) || !FiredByPlayer(p.second) || !EntOrigin(p.second, c)) continue;
            if (!ExitFloor(c, PortalNormal(p.second), f)) continue;
            float dx = f.x - td.at.x, dy = f.y - td.at.y;
            if (dx * dx + dy * dy > td.radius * td.radius) continue;
            o.cond = orangeNear;
            o.slot = orangeSlot;
            o.target = nullptr;
            o.at = oc;
            o.proximity = 40;
            o.fov = 360;
            o.what = "the orange portal: walk in, your blue is where you come out";
            return true;
        }
        double t = Now();
        if (t - g_tut.lastSweep > 0.5) {
            g_tut.lastSweep = t;
            Vec3 s, n;
            bool keep = false;
            if (g_tut.haveSpot) { // keep it while a straight shot still lands on portal surface there
                TraceHit sh;
                Vec3 d = {g_tut.spot.x - eye.x, g_tut.spot.y - eye.y, g_tut.spot.z - eye.z};
                Vec3 past = {g_tut.spot.x + d.x * 0.05f, g_tut.spot.y + d.y * 0.05f, g_tut.spot.z + d.z * 0.05f};
                if (TraceLine(eye, past, kMaskShotPortal, nullptr, sh) && sh.fraction < 1 && sh.entity == EntAt(0) &&
                    !(sh.surfaceFlags & 0x24) && !(sh.contents & 0x2)) {
                    float ex = sh.end.x - g_tut.spot.x, ey = sh.end.y - g_tut.spot.y, ez = sh.end.z - g_tut.spot.z;
                    Vec3 f;
                    keep = ex * ex + ey * ey + ez * ez < 16 * 16 && ExitFloor(g_tut.spot, g_tut.spotNormal, f) &&
                           (f.x - td.at.x) * (f.x - td.at.x) + (f.y - td.at.y) * (f.y - td.at.y) < td.radius * td.radius;
                }
            }
            if (!keep) {
                g_tut.haveSpot = SweepDestSpot(eye, td.at, td.radius, s, n);
                if (g_tut.haveSpot) {
                    g_tut.spot = s;
                    g_tut.spotNormal = n;
                    char line[128];
                    _snprintf_s(line, _TRUNCATE, "objective: tutorial spot -> point at %.0f %.0f %.0f (far side)", s.x, s.y, s.z);
                    LogTo("scan.log", line);
                }
            }
        }
        if (!g_tut.haveSpot) return false;
        o.cond = &g_tut.spotNormal; // a different goal from the walk-in spot
        o.slot = -2;
        o.target = nullptr;
        o.at = g_tut.spot;
        o.proximity = 60;
        o.fov = 360;
        o.what = "where to put your blue portal, to come out on the far side";
        o.aim = true;
        return true;
    }
    bool orangeAway = false;
    for (auto &p : g_tut.portals) {
        bool orange = false;
        EntRead(p.second, "m_bIsPortal2", orange);
        if (EntAt(p.first) != p.second || !orange || !PortalOpen(p.second) || FiredByPlayer(p.second)) continue;
        Vec3 c;
        if (!EntOrigin(p.second, c)) continue;
        if (!WalkIn(feet, c, PortalNormal(p.second), 400)) orangeAway = true;
    }
    if (!orangeAway) return false;
    // Your blue on a wall you can walk into: go in.
    for (auto &p : g_tut.portals) {
        bool orange = true;
        EntRead(p.second, "m_bIsPortal2", orange);
        Vec3 c;
        if (EntAt(p.first) != p.second || orange || !PortalOpen(p.second) || !FiredByPlayer(p.second) || !EntOrigin(p.second, c)) continue;
        if (!WalkIn(feet, c, PortalNormal(p.second), 1200)) continue;
        o.cond = p.second;
        o.slot = p.first;
        o.target = nullptr;
        o.at = c;
        o.proximity = 40;
        o.fov = 360;
        bool jump = ThingsPortalNeedsJump(p.second, c);
        o.what = jump ? "your blue portal: jump into it, and stop once through" : "your blue portal: walk in, and stop once through";
        return true;
    }
    double t = Now();
    // The spot stays put while you can still walk into a portal there, so it does not jump about as
    // you move and turn; a new one is looked for only when it is no good from where you are.
    if (t - g_tut.lastSweep > 0.5) {
        g_tut.lastSweep = t;
        // Still in a straight shot from your eye (a spot picked from elsewhere may be out of sight now).
        bool inSight = false;
        if (g_tut.haveSpot) {
            TraceHit sh;
            Vec3 d = {g_tut.spot.x - eye.x, g_tut.spot.y - eye.y, g_tut.spot.z - eye.z};
            Vec3 past = {g_tut.spot.x + d.x * 0.05f, g_tut.spot.y + d.y * 0.05f, g_tut.spot.z + d.z * 0.05f};
            if (TraceLine(eye, past, kMaskShotPortal, nullptr, sh) && sh.fraction < 1 && sh.entity == EntAt(0) &&
                !(sh.surfaceFlags & 0x24) && !(sh.contents & 0x2)) {
                float ex = sh.end.x - g_tut.spot.x, ey = sh.end.y - g_tut.spot.y, ez = sh.end.z - g_tut.spot.z;
                inSight = ex * ex + ey * ey + ez * ez < 16 * 16;
            }
        }
        if (!g_tut.haveSpot || !inSight || !WalkIn(feet, g_tut.spot, g_tut.spotNormal, 1200, 30, 90)) {
            g_tut.haveSpot = SweepWalkSpot(eye, feet, g_tut.spot, g_tut.spotNormal);
            if (g_tut.haveSpot) {
                char line[128];
                _snprintf_s(line, _TRUNCATE, "objective: tutorial spot -> point at %.0f %.0f %.0f, normal %.2f %.2f %.2f", g_tut.spot.x,
                            g_tut.spot.y, g_tut.spot.z, g_tut.spotNormal.x, g_tut.spotNormal.y, g_tut.spotNormal.z);
                LogTo("scan.log", line);
            }
        }
    }
    if (!g_tut.haveSpot) return false;
    o.cond = &g_tut;
    o.slot = -2;
    o.target = nullptr;
    o.at = g_tut.spot;
    o.proximity = 60;
    o.fov = 360;
    o.what = "where to put your blue portal";
    o.aim = true;
    return true;
}

bool StoryGoalActive(Objective &o);
int RouteActive(Objective &o);

bool GoalActive(Objective &o)
{
    if (StoryGoalActive(o)) return true;
    int r = RouteActive(o);
    if (r == 1) return true;
    if (r == 2) return false;
    if (TutorialActive(o)) return true;
    if (ElevatorActive(o)) return true;
    return WayActive(o);
}

// ---- Routes: maps with no chamber doors or standard elevator (escape, old facility, story maps)
// get an ordered list of steps from the map audit (route_data.h). A step points at a place until the
// entity that marks it is gone (a trigger_once that fired, a button killed on use, any class), or,
// for triggers that stay (ROUTE_BOX), until your feet have been inside its box. Progress is the
// furthest step done, so a skipped checkpoint never points you back. ROUTE_WAIT: while the step's
// trigger is disabled the story is not ready; the pad stays silent rather than point the way on.
// ROUTE_AREA: a puzzle area on the route; the point is the room, never a portal spot.
enum { ROUTE_BOX = 1, ROUTE_WAIT = 2, ROUTE_AREA = 4 };
struct RouteStep {
    const char *map;
    const char *end; // "*31": the brush model of the entity whose removal ends the step; "name:x": by targetname
    Vec3 at;
    float proximity;
    const char *what;
    int flags;
};
#include "route_data.h"

struct RouteState {
    bool searched = false;
    std::vector<const RouteStep *> steps;
    std::vector<int> slot;
    std::vector<void *> ent;
    std::vector<bool> done;
    int progress = -1; // the furthest step done
} g_route;

void FindRoute()
{
    g_route.searched = true;
    for (auto &s : kRoute)
        if (!_stricmp(s.map, g_map)) g_route.steps.push_back(&s);
    size_t n = g_route.steps.size();
    if (!n) return;
    g_route.slot.assign(n, -1);
    g_route.ent.assign(n, nullptr);
    g_route.done.assign(n, false);
    int missing = 0;
    for (size_t k = 0; k < n; k++) {
        const char *end = g_route.steps[k]->end;
        bool byName = !strncmp(end, "name:", 5);
        for (int i = 0; i < EntsCount(); i++) {
            void *e = EntAt(i);
            if (!e) continue;
            const char *model = nullptr;
            bool hit = byName ? !_stricmp(EntName(e), end + 5) : (EntRead(e, "m_ModelName", model) && model && !strcmp(model, end));
            if (hit) {
                g_route.slot[k] = i;
                g_route.ent[k] = e;
                break;
            }
        }
        if (!g_route.ent[k]) {
            missing++;
            char line[160];
            _snprintf_s(line, _TRUNCATE, "objective: route step %d end %s not found", (int)k, end);
            LogTo("scan.log", line);
        }
    }
    char line[96];
    _snprintf_s(line, _TRUNCATE, "objective: route of %d steps, %d ends missing", (int)n, missing);
    LogTo("scan.log", line);
}

bool InBox(void *e, const Vec3 &feet)
{
    Vec3 o, mn = {0, 0, 0}, mx = {0, 0, 0};
    if (!EntOrigin(e, o)) return false;
    EntRead(e, "m_vecMins", mn);
    EntRead(e, "m_vecMaxs", mx);
    return feet.x >= o.x + mn.x - 8 && feet.x <= o.x + mx.x + 8 && feet.y >= o.y + mn.y - 8 && feet.y <= o.y + mx.y + 8 &&
           feet.z >= o.z + mn.z - 40 && feet.z <= o.z + mx.z + 8;
}

// 0: no route here (or it is finished); 1: `o` is the step; 2: hold the pad silent (story not ready).
int RouteActive(Objective &o)
{
    if (!g_route.searched) FindRoute();
    size_t n = g_route.steps.size();
    if (!n) return 0;
    Vec3 feet = {0, 0, 0};
    void *player = EntAt(1);
    bool haveFeet = player && EntOrigin(player, feet);
    for (size_t k = 0; k < n; k++) {
        if (g_route.done[k]) continue;
        void *e = g_route.ent[k];
        bool gone = !e || EntAt(g_route.slot[k]) != e;
        bool box = !gone && (g_route.steps[k]->flags & ROUTE_BOX) && haveFeet && InBox(e, feet);
        if (gone || box) {
            g_route.done[k] = true;
            if ((int)k > g_route.progress) {
                g_route.progress = (int)k;
                char line[128];
                _snprintf_s(line, _TRUNCATE, "objective: route step %d done (%s)", (int)k, gone ? "gone" : "stood in");
                LogTo("scan.log", line);
            }
        }
    }
    for (size_t k = g_route.progress + 1; k < n; k++) {
        if (g_route.done[k]) continue;
        const RouteStep *s = g_route.steps[k];
        void *e = g_route.ent[k];
        if (s->flags & ROUTE_WAIT) {
            bool disabled = false;
            if (EntRead(e, "m_bDisabled", disabled) && disabled) return 2;
        }
        o.cond = e;
        // Steps that end by being stood in do not disappear: no slot, so the pad moves on without the
        // resolve chord the removal of a trigger plays.
        o.slot = (s->flags & ROUTE_BOX) ? -4 : g_route.slot[k];
        o.target = nullptr;
        o.at = s->at;
        o.proximity = s->proximity;
        o.fov = 360;
        o.what = s->what;
        return 1;
    }
    return 0;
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
    g_tut = Tutorial();
    g_route = RouteState();
}

void ObjectiveInit()
{
    g_pad = SynthLoad("objective");
    g_bell = SynthLoad("bell");
    g_locate = SynthLoad("locate");
    g_lock = SynthLoad("sonar_buzz");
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
    if (g_current && g_currentSlot >= 0 && EntAt(g_currentSlot) != g_current) {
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
    if (o.aim != g_aimGoal) {
        if (o.aim) ChordOff();
        else {
            AimOff();
            LockOff();
        }
        g_aimGoal = o.aim;
    }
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
    float aimPitch = atan2f(dz, flat) * kDegrees; // degrees up
    if (o.aim) {
        // The height to look at it, on the look tone's scale (look tone bend = -pitch / 89).
        float bend = aimPitch / 89.0f;
        SynthBend(g_pad, bend < -1 ? -1 : bend > 1 ? 1 : bend);
        if (!g_aimOn) {
            SynthNoteOn(g_pad, kAimKey, 0.7f);
            g_aimOn = true;
        }
        // On target: where the gun points lands within a hand of the spot, on a surface that takes a
        // portal. The scanner's portalable buzz plays at the pad's note, from straight ahead.
        TraceHit h;
        Vec3 end = {eye.x + vx * 3000, eye.y + vy * 3000, eye.z + vz * 3000};
        bool on = TraceLine(eye, end, kMaskShotPortal, nullptr, h) && h.fraction < 1 && h.entity == EntAt(0) &&
                  !(h.surfaceFlags & 0x24) && !(h.contents & 0x2);
        if (on) {
            float ex = h.end.x - at.x, ey = h.end.y - at.y, ez = h.end.z - at.z;
            on = ex * ex + ey * ey + ez * ez < 24 * 24;
        }
        static double lastAimLog = 0;
        if (t - lastAimLog > 1) {
            lastAimLog = t;
            char al[160];
            _snprintf_s(al, _TRUNCATE, "objective aim: eye %.0f %.0f %.0f hits %.0f %.0f %.0f (fraction %.2f, world %d, flags %x)", eye.x, eye.y,
                        eye.z, h.end.x, h.end.y, h.end.z, h.fraction, h.entity == EntAt(0), h.surfaceFlags);
            LogTo("scan.log", al);
        }
        if (on && g_lock) {
            SynthBend(g_lock, bend < -1 ? -1 : bend > 1 ? 1 : bend);
            SynthLevel(g_lock, settings.objectiveVolume / 100.0f, 0);
            if (!g_lockOn) {
                SynthNoteOn(g_lock, kAimKey, 0.8f);
                g_lockOn = true;
                LogTo("scan.log", "objective: on target");
            }
        } else
            LockOff();
    } else {
        for (int i = 0; i < kLayers; i++) {
            if (!g_on[i] && closeness >= kIn[i]) {
                SynthNoteOn(g_pad, kKeys[i], 0.7f);
                g_on[i] = true;
            } else if (g_on[i] && i > 0 && closeness < kIn[i] - kHysteresis) {
                SynthNoteOff(g_pad, kKeys[i]);
                g_on[i] = false;
            }
        }
    }
    if (t - g_lastNearLog > 0.5) {
        g_lastNearLog = t;
        char line[160];
        _snprintf_s(line, _TRUNCATE, "objective closeness %.2f dist %.0f off %.0f pan %.2f %s %.0f degrees up layers %d%d%d%d%d",
                    closeness, dist, off, pan, o.aim ? "aim" : "chord", aimPitch, g_on[0], g_on[1], g_on[2], g_on[3], g_on[4]);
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
    // At the pad's note: the height to look for a spot to aim at, plain A4 for a place to go.
    float bend = g_aimGoal ? atan2f(w.dz, w.flat) * kDegrees / 89.0f : 0;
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
