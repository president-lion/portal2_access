#include "things.h"
#include "captions.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "spatial.h"
#include "synth.h"
#include "trace.h"
#include <stdio.h>
#include <string.h>
#include <unordered_map>
#include <vector>

namespace p2a {

namespace {

enum Kind { Cube, FloorButton, Portal };
struct Item {
    int slot;
    void *e;
    Kind kind;
};

SynthCue *g_glass = nullptr, *g_glassChord = nullptr, *g_glassPluck = nullptr, *g_pulse = nullptr, *g_pulseChord = nullptr;
SynthCue *g_blue = nullptr, *g_orange = nullptr, *g_blueShut = nullptr, *g_orangeShut = nullptr;
std::vector<Item> g_items;
std::unordered_map<void *, bool> g_wasPressed, g_wasHeld;
double g_lastScan = 0, g_lastTick = 0;
bool g_pluckOn = false;
bool g_glassOn = false, g_pulseOn = false, g_blueOn = false, g_orangeOn = false, g_blueShutOn = false, g_orangeShutOn = false;
SynthCue *g_xyloBlue = nullptr, *g_xyloOrange = nullptr;
int g_xyloBlueOn = 0, g_xyloOrangeOn = 0; // 0 off, 1 lining up (8ths), 2 straight in (16ths)
int g_blueState = 0, g_orangeState = 0; // 0 none, 1 open to you, 2 closed off
void *g_pulseAt = nullptr, *g_glassAt = nullptr;

const int kGlassKeys[] = {61, 68, 75}; // C#4 G#4 D#5
const int kBlueKey = 45, kOrangeKey = 52; // A2, E3
const SynthStep kPulseSteps[] = {{0.0, 68, 0.7f, 0.06}, {0.125, 73, 0.7f, 0.06}, {0.25, 75, 0.7f, 0.06}, {0.375, 73, 0.7f, 0.06}};
const SynthStep kPulseChord[] = {{0, 68, 0.8f, 0.5}, {0, 73, 0.8f, 0.5}, {0, 75, 0.8f, 0.5}, {0, 80, 0.7f, 0.5}};
const SynthStep kGlassChord[] = {{0, 61, 0.8f, 1.2}, {0, 68, 0.8f, 1.2}, {0, 73, 0.8f, 1.2}, {0, 75, 0.8f, 1.2}, {0, 80, 0.7f, 1.2}};
// The glass chord plucked in 8ths (120 BPM) while the nearest cube can be picked up.
// An octave above the pad, so it stands out: C#5 G#5 D#6.
const SynthStep kPluckSteps[] = {{0.0, 73, 0.9f, 0.08}, {0.0, 80, 0.9f, 0.08}, {0.0, 87, 0.9f, 0.08},
                                 {0.25, 73, 0.9f, 0.08}, {0.25, 80, 0.9f, 0.08}, {0.25, 87, 0.9f, 0.08}};
const float kPickupRange = 110, kPickupAngle = 35; // eye to cube centre; degrees off the view
const float kCubeRange = 1200, kButtonRange = 1200, kPortalRange = 1500;
const float kDuck = 0.45f;

void Scan()
{
    g_items.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e) continue;
        const char *c = EntClass(e);
        if (!strcmp(c, "prop_weighted_cube") || !strcmp(c, "prop_monster_box"))
            g_items.push_back({i, e, Cube});
        else if (!strcmp(c, "prop_floor_button") || !strcmp(c, "prop_under_floor_button") ||
                 !strcmp(c, "prop_floor_cube_button") || !strcmp(c, "prop_floor_ball_button"))
            g_items.push_back({i, e, FloorButton});
        else if (!strcmp(c, "prop_portal"))
            g_items.push_back({i, e, Portal});
    }
}

bool Pressed(void *e)
{
    int seq = -1, down = -2;
    EntRead(e, "m_nSequence", seq);
    EntRead(e, "m_DownSequence", down);
    return seq == down;
}

void *HeldObject()
{
    void *p = EntAt(1);
    uint32_t h = 0xFFFFFFFF;
    if (!p || !EntRead(p, "m_hAttachedObject", h)) return nullptr;
    return EntFromHandle(h);
}

void Hold(SynthCue *c, bool &on, const int *keys, int n, bool want)
{
    if (want == on) return;
    for (int i = 0; i < n; i++) {
        if (want)
            SynthNoteOn(c, keys[i], 0.7f);
        else
            SynthNoteOff(c, keys[i]);
    }
    on = want;
}

// A portal you could walk into now: its partner is open, and nothing you would bump into (glass,
// grates, clips) stands between you and it. Otherwise it is closed off.
bool Reachable(void *portal, const Vec3 &eye, const Vec3 &at)
{
    uint32_t h = 0xFFFFFFFF;
    void *other = EntRead(portal, "m_hLinkedPortal", h) ? EntFromHandle(h) : nullptr;
    bool otherOpen = false;
    if (!other || !EntRead(other, "m_bActivated", otherOpen) || !otherOpen) return false;
    TraceHit hit;
    if (!TraceLine(eye, at, kMaskPlayerSolid, portal, hit)) return true;
    if (hit.fraction >= 0.999f) return true;
    float dx = hit.end.x - at.x, dy = hit.end.y - at.y, dz = hit.end.z - at.z;
    return dx * dx + dy * dy + dz * dz < 40 * 40;
}

// Lined up to enter: a wall portal at walking height or a floor portal at or below your feet,
// within reach on foot, with nothing in the way. `toward` is where to head to go in. A wall portal
// is about 64 wide and you are 32, so you have to come at it along its middle: while you are off
// that line, `toward` is a point out on the line in front of it (halfway between you and the wall,
// at least 40 out), so heading for the sound brings you onto it; once on the line, the portal
// itself. Returns 0 (not enterable), 1 (lining up), 2 (on the line and facing in: walk straight) or
// 3 (the same, but you have to jump in: the wall leans or has a lip below the hole).
const float kEnterRange = 250;
// How far either side of the middle line you still fit through: the hole is 64 wide and you are a
// 32 unit box that does not turn, so on a wall at 45 degrees your corners reach 22.6 units sideways
// and only about 9 units of room are left.
float OnLine(float nx, float ny) { float r = 32 - 16 * (fabsf(nx) + fabsf(ny)); return r - 3 > 3 ? r - 3 : 3; }
const float kFacingIn = 0.94f; // cos 20 degrees
// The xylophone plays each portal's own note, two octaves up: 8ths while lining up, 16ths when you
// are on the line and facing in.
const SynthStep kXyloBlue[] = {{0, kBlueKey + 24, 0.8f, 0.08}, {0.25, kBlueKey + 24, 0.8f, 0.08}};
const SynthStep kXyloOrange[] = {{0, kOrangeKey + 24, 0.8f, 0.08}, {0.25, kOrangeKey + 24, 0.8f, 0.08}};
const SynthStep kXyloBlueIn[] = {{0, kBlueKey + 24, 0.9f, 0.06}, {0.125, kBlueKey + 24, 0.9f, 0.06},
                                 {0.25, kBlueKey + 24, 0.9f, 0.06}, {0.375, kBlueKey + 24, 0.9f, 0.06}};
const SynthStep kXyloOrangeIn[] = {{0, kOrangeKey + 24, 0.9f, 0.06}, {0.125, kOrangeKey + 24, 0.9f, 0.06},
                                   {0.25, kOrangeKey + 24, 0.9f, 0.06}, {0.375, kOrangeKey + 24, 0.9f, 0.06}};
// Straight in, but you must jump: a quick rising run up the portal's note (root, third, fifth, octave)
// then a rest, over and over.
const SynthStep kXyloBlueJump[] = {{0, kBlueKey + 24, 0.9f, 0.05}, {0.0625, kBlueKey + 28, 0.9f, 0.05},
                                   {0.125, kBlueKey + 31, 0.9f, 0.05}, {0.1875, kBlueKey + 36, 0.9f, 0.08}};
const SynthStep kXyloOrangeJump[] = {{0, kOrangeKey + 24, 0.9f, 0.05}, {0.0625, kOrangeKey + 28, 0.9f, 0.05},
                                     {0.125, kOrangeKey + 31, 0.9f, 0.05}, {0.1875, kOrangeKey + 36, 0.9f, 0.08}};

// Portals you were stopped short of while walking straight in (a leaning wall or a lip below the
// hole: the game decides, a trace cannot tell): from then on they ask for a jump. Kept by entity
// and place, so a portal shot somewhere else starts fresh.
struct JumpPortal {
    void *e;
    Vec3 at;
};
std::vector<JumpPortal> g_jump;
double g_stuckSince = 0;

bool NeedsJump(void *portal, const Vec3 &c)
{
    for (auto &j : g_jump) {
        float dx = j.at.x - c.x, dy = j.at.y - c.y, dz = j.at.z - c.z;
        if (j.e == portal && dx * dx + dy * dy + dz * dz < 4 * 4) return true;
    }
    return false;
}

// Walking straight in: pushing forward, close in front, barely moving toward it for 0.3 s.
void WatchStuck(void *portal, const Vec3 &c, float nx, float ny, const Vec3 &feet, float front)
{
    void *p = EntAt(1);
    int buttons = 0;
    Vec3 v = {0, 0, 0};
    double t = Now();
    if (!p || !EntRead(p, "m_nButtons", buttons) || !(buttons & 8) || front > 64 || NeedsJump(portal, c)) {
        g_stuckSince = 0;
        return;
    }
    EntRead(p, "m_vecAbsVelocity", v);
    if (-(v.x * nx + v.y * ny) > 40) {
        g_stuckSince = 0;
        return;
    }
    if (!g_stuckSince) g_stuckSince = t;
    if (t - g_stuckSince < 0.3) return;
    g_jump.push_back({portal, c});
    g_stuckSince = 0;
    char line[128];
    _snprintf_s(line, _TRUNCATE, "thing portal at %.0f %.0f %.0f: stopped %.0f out walking in, needs a jump", c.x, c.y, c.z, front);
    LogTo("scan.log", line);
}

int Enterable(void *portal, const Vec3 &eye, const Vec3 &centre, float yaw, Vec3 &toward)
{
    Vec3 feet;
    void *p = EntAt(1);
    Vec3 ang = {0, 0, 0};
    if (!p || !EntOrigin(p, feet) || !EntRead(portal, "m_angAbsRotation", ang)) return false;
    const float deg = 57.2957795f;
    float cp = cosf(ang.x / deg);
    Vec3 f = {cp * cosf(ang.y / deg), cp * sinf(ang.y / deg), -sinf(ang.x / deg)};
    float dx = centre.x - feet.x, dy = centre.y - feet.y;
    if (dx * dx + dy * dy > kEnterRange * kEnterRange) return false;
    float up = centre.z - feet.z;
    int mode = 1;
    if (f.z > 0.7f) { // floor portal: walk or drop in
        if (up > 8 || up < -kEnterRange) return 0;
        toward = centre;
        if (dx * dx + dy * dy < 12 * 12) mode = 2;
    } else if (fabsf(f.z) < 0.5f) { // wall portal: its middle at walking height
        if (up < 20 || up > 100) return 0;
        float flen = sqrtf(f.x * f.x + f.y * f.y);
        float nx = f.x / flen, ny = f.y / flen;
        float front = (feet.x - centre.x) * nx + (feet.y - centre.y) * ny;
        float side = (feet.x - centre.x) * -ny + (feet.y - centre.y) * nx;
        if (front > 8 && fabsf(side) <= OnLine(nx, ny)) {
            toward = centre;
            float fx = cosf(yaw / deg), fy = sinf(yaw / deg);
            if (-(fx * nx + fy * ny) >= kFacingIn) {
                WatchStuck(portal, centre, nx, ny, feet, front);
                mode = NeedsJump(portal, centre) ? 3 : 2;
            }
        } else {
            float out = front * 0.5f > 40 ? front * 0.5f : 40;
            toward = {centre.x + nx * out, centre.y + ny * out, centre.z};
        }
    } else {
        return 0; // ceiling or steep: not on foot
    }
    TraceHit hit;
    Vec3 waist = {feet.x, feet.y, feet.z + 36};
    if (!TraceLine(waist, toward, kMaskPlayerSolid, portal, hit)) return mode;
    if (hit.fraction >= 0.999f) return mode;
    float ex = hit.end.x - toward.x, ey = hit.end.y - toward.y, ez = hit.end.z - toward.z;
    return ex * ex + ey * ey + ez * ez < 40 * 40 ? mode : 0;
}

void Log1(const char *what, void *e, const Where &w)
{
    char line[200];
    _snprintf_s(line, _TRUNCATE, "thing %s: %s \"%s\" dist %.0f pan %.2f", what, EntClass(e), EntName(e), w.dist, w.pan);
    LogTo("scan.log", line);
}

void AllOff()
{
    Hold(g_glass, g_glassOn, kGlassKeys, 3, false);
    Hold(g_blue, g_blueOn, &kBlueKey, 1, false);
    Hold(g_orange, g_orangeOn, &kOrangeKey, 1, false);
    Hold(g_blueShut, g_blueShutOn, &kBlueKey, 1, false);
    Hold(g_orangeShut, g_orangeShutOn, &kOrangeKey, 1, false);
    g_blueState = g_orangeState = 0;
    if (g_xyloBlueOn) SynthLoopStop(g_xyloBlue);
    if (g_xyloOrangeOn) SynthLoopStop(g_xyloOrange);
    g_xyloBlueOn = g_xyloOrangeOn = 0;
    if (g_pulseOn) SynthLoopStop(g_pulse);
    g_pulseOn = false;
    if (g_pluckOn && g_glassPluck) SynthLoopStop(g_glassPluck);
    g_pluckOn = false;
    g_pulseAt = g_glassAt = nullptr;
}

} // namespace

void ThingsInit()
{
    g_glass = SynthLoad("glass");
    g_glassChord = SynthLoad("glass");
    g_glassPluck = SynthLoad("glass_pluck");
    g_pulse = SynthLoad("pulse");
    g_pulseChord = SynthLoad("pulse");
    g_blue = SynthLoad("hum_blue");
    g_orange = SynthLoad("hum_orange");
    g_blueShut = SynthLoad("hum_blue_closed");
    g_orangeShut = SynthLoad("hum_orange_closed");
    g_xyloBlue = SynthLoad("xylo");
    g_xyloOrange = SynthLoad("xylo");
}

bool ThingsPortalNeedsJump(void *portal, const Vec3 &centre) { return NeedsJump(portal, centre); }

void ThingsLevelStart()
{
    g_jump.clear();
    HeardReset();
    g_lastScan = 0;
    g_wasPressed.clear();
    g_wasHeld.clear();
}

void ThingsLevelEnd()
{
    AllOff();
    g_items.clear();
    g_wasPressed.clear();
    g_wasHeld.clear();
}

void ThingsTick()
{
    if (!g_glass || !g_pulse || !g_blue || !g_orange || !g_blueShut || !g_orangeShut || !EntsReady()) return;
    double t = Now();
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
    if (!NavInLevel() || GameUIVisible()) {
        AllOff();
        return;
    }
    if (t - g_lastScan > 2.0) {
        g_lastScan = t;
        Scan();
    }
    Vec3 eye, at;
    float pitch, yaw;
    if (!EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) return;
    float duck = DialoguePlaying() ? kDuck : 1;
    void *held = HeldObject();
    const Item *cube = nullptr, *button = nullptr, *blue = nullptr, *orange = nullptr;
    Where cw = {}, bw = {}, blw = {}, ow = {};
    Vec3 blueAt = {}, orangeAt = {};
    for (auto &it : g_items) {
        if (EntAt(it.slot) != it.e) continue;
        // A portal's origin is the middle of its hole; its bounds are not (they sit 32 units off).
        if (it.kind == Portal ? !EntOrigin(it.e, at) : !EntCentre(it.e, at)) continue;
        Where w = Locate(eye, pitch, yaw, at);
        // Portals are heard through glass (muffled when closed off); everything else only in this area.
        bool heard = Heard(it.e, eye, at, w.dist, it.kind == Portal ? kMaskVisible : kMaskSolid);
        switch (it.kind) {
        case Cube: {
            int type = -1;
            EntRead(it.e, "m_nCubeType", type); // every kind for now (companion, reflection, sphere, antique, monster box)
            bool isHeld = it.e == held;
            if (isHeld && !g_wasHeld[it.e]) {
                Log1("picked up", it.e, w);
                if (settings.cubeSound) {
                    SynthLevel(g_glassChord, settings.cubeVolume / 100.0f, 0);
                    SynthLoop(g_glassChord, kGlassChord, 5, 1.2, true);
                }
            }
            g_wasHeld[it.e] = isHeld;
            if (!isHeld && heard && w.dist < kCubeRange && (!cube || w.dist < cw.dist)) {
                cube = &it;
                cw = w;
            }
            break;
        }
        case FloorButton: {
            bool down = Pressed(it.e);
            if (down && !g_wasPressed[it.e]) {
                Log1("pressed", it.e, w);
                if (settings.floorButtonSound && heard && w.dist < kButtonRange) {
                    SynthLevel(g_pulseChord, DistanceLevel(settings.floorButtonVolume / 100.0f, w.dist, kButtonRange), w.pan);
                    SynthLoop(g_pulseChord, kPulseChord, 4, 0.5, true);
                }
            }
            g_wasPressed[it.e] = down;
            if (!down && heard && w.dist < kButtonRange && (!button || w.dist < bw.dist)) {
                button = &it;
                bw = w;
            }
            break;
        }
        case Portal: {
            bool open = false, orangeOne = false;
            EntRead(it.e, "m_bActivated", open);
            EntRead(it.e, "m_bIsPortal2", orangeOne);
            if (!open || !heard || w.dist > kPortalRange) break;
            if (orangeOne && (!orange || w.dist < ow.dist)) {
                orange = &it;
                ow = w;
                orangeAt = at;
            } else if (!orangeOne && (!blue || w.dist < blw.dist)) {
                blue = &it;
                blw = w;
                blueAt = at;
            }
            break;
        }
        }
    }
    // Cube: the glass pad, held while one is about.
    bool wantGlass = cube && settings.cubeSound;
    if (wantGlass) SynthLevel(g_glass, DistanceLevel(settings.cubeVolume / 100.0f, cw.dist, kCubeRange) * duck, cw.pan);
    if (wantGlass && g_glassAt != cube->e) Log1("cube", cube->e, cw);
    g_glassAt = wantGlass ? cube->e : nullptr;
    Hold(g_glass, g_glassOn, kGlassKeys, 3, wantGlass);
    // ...and plucked in 8ths while you could pick it up: near, facing it, pickup allowed.
    bool canPick = false;
    if (wantGlass && g_glassPluck && !held && cw.dist <= kPickupRange && cw.off <= kPickupAngle) {
        bool disabled = false;
        EntRead(cube->e, "m_bPickupDisabled", disabled);
        canPick = !disabled;
    }
    if (canPick) {
        SynthLevel(g_glassPluck, settings.cubeVolume / 100.0f * (duck < 1 ? 0.75f : 1.0f), cw.pan);
        if (!g_pluckOn) {
            SynthLoop(g_glassPluck, kPluckSteps, 6, 0.5, false);
            Log1("cube in reach", cube->e, cw);
        }
    } else if (g_pluckOn) {
        SynthLoopStop(g_glassPluck);
    }
    g_pluckOn = canPick;
    // Floor button: the pulse figure.
    if (button && settings.floorButtonSound) {
        SynthLevel(g_pulse, DistanceLevel(settings.floorButtonVolume / 100.0f, bw.dist, kButtonRange) * duck, bw.pan);
        if (!g_pulseOn) SynthLoop(g_pulse, kPulseSteps, 4, 0.5, false);
        if (g_pulseAt != button->e) Log1("button", button->e, bw);
        g_pulseOn = true;
        g_pulseAt = button->e;
    } else if (g_pulseOn) {
        SynthLoopStop(g_pulse);
        g_pulseOn = false;
        g_pulseAt = nullptr;
    }
    // Portals: a hum each, bright when you can walk into it, muffled when closed off.
    int blueState = blue && settings.portalSound ? (Reachable(blue->e, eye, blueAt) ? 1 : 2) : 0;
    int orangeState = orange && settings.portalSound ? (Reachable(orange->e, eye, orangeAt) ? 1 : 2) : 0;
    if (blueState) {
        float lv = DistanceLevel(settings.portalVolume / 100.0f, blw.dist, kPortalRange) * duck;
        SynthLevel(blueState == 1 ? g_blue : g_blueShut, lv, blw.pan);
    }
    if (orangeState) {
        float lv = DistanceLevel(settings.portalVolume / 100.0f, ow.dist, kPortalRange) * duck;
        SynthLevel(orangeState == 1 ? g_orange : g_orangeShut, lv, ow.pan);
    }
    const char *names[] = {"off", "open to you", "closed off"};
    char line[256];
    if (blueState != g_blueState) {
        _snprintf_s(line, _TRUNCATE, "thing blue portal %s", names[blueState]);
        LogTo("scan.log", line);
    }
    if (orangeState != g_orangeState) {
        _snprintf_s(line, _TRUNCATE, "thing orange portal %s", names[orangeState]);
        LogTo("scan.log", line);
    }
    g_blueState = blueState;
    g_orangeState = orangeState;
    Hold(g_blue, g_blueOn, &kBlueKey, 1, blueState == 1);
    Hold(g_blueShut, g_blueShutOn, &kBlueKey, 1, blueState == 2);
    Hold(g_orange, g_orangeOn, &kOrangeKey, 1, orangeState == 1);
    Hold(g_orangeShut, g_orangeShutOn, &kOrangeKey, 1, orangeState == 2);
    // Lined up to go in: the portal's note on a xylophone, from the way in.
    struct X {
        SynthCue *cue;
        int &on;
        const Item *item;
        int state;
        Vec3 at;
        const SynthStep *steps, *stepsIn, *stepsJump;
        const char *name;
    } xs[] = {{g_xyloBlue, g_xyloBlueOn, blue, blueState, blueAt, kXyloBlue, kXyloBlueIn, kXyloBlueJump, "blue"},
              {g_xyloOrange, g_xyloOrangeOn, orange, orangeState, orangeAt, kXyloOrange, kXyloOrangeIn, kXyloOrangeJump, "orange"}};
    for (auto &x : xs) {
        Vec3 toward;
        int want = x.cue && x.state == 1 ? Enterable(x.item->e, eye, x.at, yaw, toward) : 0;
        if (want) {
            Where tw = Locate(eye, pitch, yaw, toward);
            SynthLevel(x.cue, settings.portalVolume / 100.0f * duck, tw.pan);
            if (x.on != want) {
                if (want == 3) SynthLoop(x.cue, x.stepsJump, 4, 0.5, false);
                else if (want == 2) SynthLoop(x.cue, x.stepsIn, 4, 0.5, false);
                else SynthLoop(x.cue, x.steps, 2, 0.5, false);
                _snprintf_s(line, _TRUNCATE, "thing %s portal %s, pan %.2f, toward %.0f %.0f %.0f, portal %.0f %.0f %.0f, eye %.0f %.0f, yaw %.0f",
                            x.name, want == 3 ? "jump in" : want == 2 ? "straight in" : "lining up", tw.pan, toward.x, toward.y, toward.z, x.at.x, x.at.y, x.at.z, eye.x,
                            eye.y, yaw);
                LogTo("scan.log", line);
            }
        } else if (x.on) {
            SynthLoopStop(x.cue);
            _snprintf_s(line, _TRUNCATE, "thing %s portal no longer lined up", x.name);
            LogTo("scan.log", line);
        }
        x.on = want;
    }
}

} // namespace p2a
