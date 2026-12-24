// Facing and looking. Source has no compass; the mod calls +Y north (Hammer's top view), so yaw 90 is
// north and yaw 0 is east.
#include "nav.h"
#include "audio.h"
#include "game.h"
#include "log.h"
#include "settings.h"
#include "speech.h"
#include "strings.h"
#include <math.h>
#include <stdio.h>
#include <string>

namespace p2a {

namespace {

bool g_inLevel = false;
Sound *g_blip = nullptr;
float g_lastYaw = 0;
bool g_haveYaw = false;
double g_lastBlip = 0;
float g_yawAtBlip = 0;

const float kBlipInterval = 0.25f; // seconds between blips while turning
const float kTurnThreshold = 2.0f; // degrees turned since the last blip
const float kFifth = 7.0f;         // semitones

bool GetAngles(float &pitch, float &yaw)
{
    if (!g.engineClient) return false;
    float a[3] = {0, 0, 0};
    vcall<void, float *>(g.engineClient, vt::EngineClient_GetViewAngles, a);
    pitch = a[0];
    yaw = a[1];
    return true;
}

float Wrap180(float d)
{
    while (d > 180) d -= 360;
    while (d < -180) d += 360;
    return d;
}

// Clockwise degrees from north, 0..360.
float Bearing(float yaw)
{
    float b = 90.0f - yaw;
    while (b < 0) b += 360;
    while (b >= 360) b -= 360;
    return b;
}

void Blip(float yaw)
{
    float b = Bearing(yaw) * 3.14159265f / 180.0f;
    // North is the reference: facing east, north is on your left, so the blip pans left.
    float pan = -sinf(b);
    float semis = kFifth * cosf(b); // a fifth up facing north, a fifth down facing south
    float rate = powf(2.0f, semis / 12.0f);
    Play(g_blip, settings.turnToneVolume / 100.0f, pan, rate);
    char buf[96];
    _snprintf_s(buf, _TRUNCATE, "blip bearing %.0f pan %.2f semis %.1f", Bearing(yaw), pan, semis);
    LogTo("nav.log", buf);
}

std::string PitchText(float pitch)
{
    char buf[64];
    if (fabsf(pitch) < 3) return str::LookLevel;
    if (pitch <= -85) return str::LookStraightUp;
    if (pitch >= 85) return str::LookStraightDown;
    _snprintf_s(buf, _TRUNCATE, pitch < 0 ? str::LookUpFmt : str::LookDownFmt, (int)(fabsf(pitch) + 0.5f));
    return buf;
}

} // namespace

void NavInit() { g_blip = SoundLoad("turn", SoundSynthBlip); }

void NavLevelStart()
{
    g_inLevel = true;
    g_haveYaw = false;
}

void NavLevelEnd() { g_inLevel = false; }

void NavTick()
{
    if (!g_inLevel || GameUIVisible()) {
        g_haveYaw = false;
        return;
    }
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    double t = Now();
    if (!g_haveYaw) {
        g_haveYaw = true;
        g_lastYaw = g_yawAtBlip = yaw;
        g_lastBlip = t;
        return;
    }
    g_lastYaw = yaw;
    if (!settings.turnTone) return;
    if (t - g_lastBlip >= kBlipInterval && fabsf(Wrap180(yaw - g_yawAtBlip)) >= kTurnThreshold) {
        Blip(yaw);
        g_lastBlip = t;
        g_yawAtBlip = yaw;
    } else if (t - g_lastBlip >= kBlipInterval) {
        // Not turning: the next turn blips as soon as it passes the threshold.
        g_yawAtBlip = yaw;
        g_lastBlip = t - kBlipInterval;
    }
}

void NavPitchStep(int dir)
{
    if (!g_inLevel) return;
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    static const float grid[] = {-89, -45, 0, 45, 89};
    float target = pitch;
    if (dir < 0) {
        for (int i = 4; i >= 0; i--)
            if (grid[i] < pitch - 2) {
                target = grid[i];
                break;
            }
    } else {
        for (int i = 0; i < 5; i++)
            if (grid[i] > pitch + 2) {
                target = grid[i];
                break;
            }
    }
    NavSetAngles(target, yaw);
    Speak(PitchText(target));
}

void NavSayFacing()
{
    if (!g_inLevel) return;
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    float b = Bearing(yaw);
    int idx = (int)((b + 22.5f) / 45.0f) % 8;
    char buf[128];
    _snprintf_s(buf, _TRUNCATE, str::FacingFmt, str::Compass[idx], (int)(b + 0.5f) % 360, PitchText(pitch).c_str());
    Speak(buf);
}

void NavSetAngles(float pitch, float yaw)
{
    if (!g.engineClient) return;
    float a[3] = {pitch, yaw, 0};
    vcall<void, float *>(g.engineClient, vt::EngineClient_SetViewAngles, a);
}

} // namespace p2a
