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

} // namespace

void BumpInit() { g_kick = SynthLoad("kick"); }

void BumpTick()
{
    if (!g_kick || !EntsReady() || !TraceReady()) return;
    double t = Now();
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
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
