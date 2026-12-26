#include "bump.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "synth.h"
#include "trace.h"
#include <math.h>
#include <stdio.h>

namespace p2a {

namespace {

SynthCue *g_kick = nullptr;
double g_lastTick = 0, g_lastKick = 0;
bool g_touching = false;
const int kKickKey = 36; // C2
const double kRepeat = 0.7;
// CUserCmd buttons, as the player entity keeps them in m_nButtons.
const int IN_FORWARD = 1 << 3, IN_BACK = 1 << 4, IN_MOVELEFT = 1 << 9, IN_MOVERIGHT = 1 << 10;
const SynthStep kKick[] = {{0, kKickKey, 1.0f, 0.12}};

// Coming out of a portal: a quick rising run on the xylophone, the moment you are through.
SynthCue *g_through = nullptr;
const SynthStep kThrough[] = {{0, 84, 0.9f, 0.05}, {0.05, 88, 0.9f, 0.05}, {0.1, 91, 0.9f, 0.05}, {0.15, 96, 0.9f, 0.1}};
Vec3 g_lastPos = {0, 0, 0};
bool g_havePos = false;

// A drop ahead: while you walk toward an edge with more than a jump's height below it, a low dark
// pulse in 8ths from that side, faster when it is right in front of your feet.
SynthCue *g_ledge = nullptr;
int g_ledgeOn = 0; // 0 off, 1 near (8ths), 2 at the edge (16ths)
const SynthStep kLedgeNear[] = {{0, 45, 0.9f, 0.1}, {0.25, 45, 0.9f, 0.1}};
const SynthStep kLedgeEdge[] = {{0, 45, 1.0f, 0.06}, {0.125, 45, 1.0f, 0.06}, {0.25, 45, 1.0f, 0.06}, {0.375, 45, 1.0f, 0.06}};

// Edge stop: walking toward a drop, at the edge your movement keys are let go (as if released) with
// a double knock. Press again to step off on purpose: it does not stop you again until you have been
// away from every edge.
bool g_edgeArmed = true;
const SynthStep kEdgeStop[] = {{0, 48, 1.0f, 0.08}, {0.1, 48, 1.0f, 0.08}};

void LedgeOff()
{
    if (g_ledgeOn && g_ledge) SynthLoopStop(g_ledge);
    g_ledgeOn = 0;
}

// Would you still stand here (the player's footprint, x and y)? Floor within 72 below your feet
// under any part of a 32 unit box: what the game itself stands you on.
bool FloorAt(const Vec3 &feet, float x, float y)
{
    Vec3 a = {x, y, feet.z + 18}, b = {x, y, feet.z - 72}, half = {15.9f, 15.9f, 1};
    TraceHit h;
    if (!TraceBox(a, b, half, kMaskPlayerSolid, h)) return true;
    return h.fraction < 1 || h.startSolid;
}

void AwareTick(void *p, const Vec3 &o, int buttons, float yaw)
{
    double t = Now();
    if (g_havePos) {
        float dx = o.x - g_lastPos.x, dy = o.y - g_lastPos.y, dz = o.z - g_lastPos.z;
        if (dx * dx + dy * dy + dz * dz > 64 * 64 && g_through) {
            SynthLevel(g_through, settings.portalVolume / 100.0f, 0);
            SynthLoop(g_through, kThrough, 4, 0.4, true);
            LogTo("nav.log", "through a portal");
        }
    }
    g_lastPos = o;
    g_havePos = true;
    // Where you are heading: the keys you hold, else how you are moving.
    const float deg = 57.2957795f;
    float fwd = (buttons & IN_FORWARD ? 1.f : 0.f) - (buttons & IN_BACK ? 1.f : 0.f);
    float side = (buttons & IN_MOVERIGHT ? 1.f : 0.f) - (buttons & IN_MOVELEFT ? 1.f : 0.f);
    float cy = cosf(yaw / deg), sy = sinf(yaw / deg);
    float wx = fwd * cy + side * sy, wy = fwd * sy - side * cy;
    Vec3 v = {0, 0, 0};
    EntRead(p, "m_vecAbsVelocity", v);
    uint32_t ground = 0xFFFFFFFF;
    EntRead(p, "m_hGroundEntity", ground);
    float len = sqrtf(wx * wx + wy * wy);
    if (len < 0.1f) {
        wx = v.x;
        wy = v.y;
        len = sqrtf(wx * wx + wy * wy);
        if (len < 40) len = 0;
    }
    if (!g_ledge || len == 0 || ground == 0xFFFFFFFF || !settings.wallBump) {
        LedgeOff();
        return;
    }
    bool keys = (buttons & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)) != 0;
    wx /= len;
    wy /= len;
    int want = 0;
    if (!FloorAt(o, o.x + wx * 32, o.y + wy * 32)) want = 2;
    else if (!FloorAt(o, o.x + wx * 96, o.y + wy * 96)) want = 1;
    if (want == 2 && keys && g_edgeArmed && settings.edgeStop) {
        ClientCmd("-forward; -back; -moveleft; -moveright");
        g_edgeArmed = false;
        if (g_kick) {
            SynthLevel(g_kick, settings.wallBumpVolume / 100.0f, 0);
            SynthLoop(g_kick, kEdgeStop, 2, 0.4, true);
        }
        LogTo("nav.log", "ledge: edge stop");
    }
    if (!want) g_edgeArmed = true;
    if (want) {
        float rel = atan2f(wy, wx) - yaw / deg;
        SynthLevel(g_ledge, settings.wallBumpVolume / 100.0f, -sinf(rel));
        if (want != g_ledgeOn) {
            if (want == 2) SynthLoop(g_ledge, kLedgeEdge, 4, 0.5, false);
            else SynthLoop(g_ledge, kLedgeNear, 2, 0.5, false);
            LogTo("nav.log", want == 2 ? "ledge: at the edge" : "ledge: drop ahead");
        }
        g_ledgeOn = want;
    } else
        LedgeOff();
    (void)t;
}

} // namespace

void BumpInit()
{
    g_kick = SynthLoad("kick");
    g_through = SynthLoad("xylo");
    g_ledge = SynthLoad("sonar_dark");
}

void BumpTick()
{
    if (!g_kick || !EntsReady() || !TraceReady()) return;
    double t = Now();
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
    if (!NavInLevel() || GameUIVisible()) {
        LedgeOff();
        g_havePos = false;
    } else {
        void *pl = EntAt(1);
        int b = 0;
        Vec3 po;
        float pp, py;
        if (pl && EntRead(pl, "m_nButtons", b) && EntOrigin(pl, po) && NavGetAngles(pp, py)) AwareTick(pl, po, b, py);
    }
    if (!settings.wallBump || !NavInLevel() || GameUIVisible()) {
        g_touching = false;
        return;
    }
    void *p = EntAt(1);
    int buttons = 0;
    Vec3 o;
    float pitch, yaw;
    if (!p || !EntRead(p, "m_nButtons", buttons) || !EntOrigin(p, o) || !NavGetAngles(pitch, yaw)) return;
    float fwd = (buttons & IN_FORWARD ? 1.f : 0.f) - (buttons & IN_BACK ? 1.f : 0.f);
    float side = (buttons & IN_MOVERIGHT ? 1.f : 0.f) - (buttons & IN_MOVELEFT ? 1.f : 0.f);
    if (fwd == 0 && side == 0) {
        g_touching = false;
        return;
    }
    const float deg = 57.2957795f;
    float cy = cosf(yaw / deg), sy = sinf(yaw / deg);
    // Forward is (cos, sin); right is (sin, -cos) since yaw grows to the left.
    float wx = fwd * cy + side * sy, wy = fwd * sy - side * cy;
    float len = sqrtf(wx * wx + wy * wy);
    wx /= len;
    wy /= len;
    // The player's hull above step height, nudged a little the way you push.
    Vec3 half = {15.5f, 15.5f, 16};
    Vec3 a = {o.x, o.y, o.z + 38}, b = {o.x + wx * 6, o.y + wy * 6, o.z + 38};
    TraceHit h;
    if (!TraceBox(a, b, half, kMaskPlayerSolid, h)) return;
    bool wall = h.fraction < 1 && fabsf(h.normal.z) < 0.7f;
    Vec3 v = {0, 0, 0};
    EntRead(p, "m_vecAbsVelocity", v);
    float along = v.x * wx + v.y * wy;
    if (!wall || along > 60) {
        g_touching = false;
        return;
    }
    if (g_touching && t - g_lastKick < kRepeat) return;
    // Pan toward the wall: its normal points back at you.
    float rel = atan2f(-h.normal.y, -h.normal.x) - yaw / deg;
    float pan = -sinf(rel);
    SynthLevel(g_kick, settings.wallBumpVolume / 100.0f, pan);
    SynthLoop(g_kick, kKick, 1, 0.3, true);
    if (!g_touching) {
        char line[96];
        _snprintf_s(line, _TRUNCATE, "wall bump pan %.2f", pan);
        LogTo("nav.log", line);
    }
    g_touching = true;
    g_lastKick = t;
}

} // namespace p2a
