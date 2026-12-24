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

SynthCue *g_glass = nullptr, *g_glassChord = nullptr, *g_pulse = nullptr, *g_pulseChord = nullptr;
SynthCue *g_blue = nullptr, *g_orange = nullptr;
std::vector<Item> g_items;
std::unordered_map<void *, bool> g_wasPressed, g_wasHeld;
double g_lastScan = 0, g_lastTick = 0;
bool g_glassOn = false, g_pulseOn = false, g_blueOn = false, g_orangeOn = false;
void *g_pulseAt = nullptr, *g_glassAt = nullptr;

const int kGlassKeys[] = {61, 68, 75}; // C#4 G#4 D#5
const int kBlueKey = 45, kOrangeKey = 52; // A2, E3
const SynthStep kPulseSteps[] = {{0.0, 68, 0.7f, 0.06}, {0.125, 73, 0.7f, 0.06}, {0.25, 75, 0.7f, 0.06}, {0.375, 73, 0.7f, 0.06}};
const SynthStep kPulseChord[] = {{0, 68, 0.8f, 0.5}, {0, 73, 0.8f, 0.5}, {0, 75, 0.8f, 0.5}, {0, 80, 0.7f, 0.5}};
const SynthStep kGlassChord[] = {{0, 61, 0.8f, 1.2}, {0, 68, 0.8f, 1.2}, {0, 73, 0.8f, 1.2}, {0, 75, 0.8f, 1.2}, {0, 80, 0.7f, 1.2}};
const float kCubeRange = 1200, kButtonRange = 1200, kPortalRange = 1500;
const float kDuck = 0.45f;

void Scan()
{
    g_items.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e) continue;
        const char *c = EntClass(e);
        if (!strcmp(c, "prop_weighted_cube"))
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
    if (g_pulseOn) SynthLoopStop(g_pulse);
    g_pulseOn = false;
    g_pulseAt = g_glassAt = nullptr;
}

} // namespace

void ThingsInit()
{
    g_glass = SynthLoad("glass");
    g_glassChord = SynthLoad("glass");
    g_pulse = SynthLoad("pulse");
    g_pulseChord = SynthLoad("pulse");
    g_blue = SynthLoad("hum_blue");
    g_orange = SynthLoad("hum_orange");
}

void ThingsLevelStart()
{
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
    if (!g_glass || !g_pulse || !g_blue || !g_orange || !EntsReady()) return;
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
    for (auto &it : g_items) {
        if (EntAt(it.slot) != it.e || !EntCentre(it.e, at)) continue;
        Where w = Locate(eye, pitch, yaw, at);
        bool heard = Heard(it.e, eye, at, w.dist);
        switch (it.kind) {
        case Cube: {
            int type = -1;
            EntRead(it.e, "m_nCubeType", type);
            if (type != 0) break; // regular cubes only, for now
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
            } else if (!orangeOne && (!blue || w.dist < blw.dist)) {
                blue = &it;
                blw = w;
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
    // Portals: a hum each.
    bool wantBlue = blue && settings.portalSound, wantOrange = orange && settings.portalSound;
    if (wantBlue) SynthLevel(g_blue, DistanceLevel(settings.portalVolume / 100.0f, blw.dist, kPortalRange) * duck, blw.pan);
    if (wantOrange) SynthLevel(g_orange, DistanceLevel(settings.portalVolume / 100.0f, ow.dist, kPortalRange) * duck, ow.pan);
    if (wantBlue != g_blueOn) LogTo("scan.log", wantBlue ? "thing blue portal hum on" : "thing blue portal hum off");
    if (wantOrange != g_orangeOn) LogTo("scan.log", wantOrange ? "thing orange portal hum on" : "thing orange portal hum off");
    Hold(g_blue, g_blueOn, &kBlueKey, 1, wantBlue);
    Hold(g_orange, g_orangeOn, &kOrangeKey, 1, wantOrange);
}

} // namespace p2a
