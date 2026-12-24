// Facing and looking. Source has no compass; the mod calls +Y north (Hammer's top view), so yaw 90 is
// north and yaw 0 is east.
#include "nav.h"
#include "audio.h"
#include "synth.h"
#include "game.h"
#include "log.h"
#include "settings.h"
#include "speech.h"
#include "strings.h"
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string>

namespace p2a {

namespace {

bool g_inLevel = false;
Sound *g_blip = nullptr;      // WAV override or built-in blip
SynthCue *g_turnCue = nullptr; // sounds\turn.calmsynth, played live
SynthCue *g_lookCue = nullptr; // sounds\look.calmsynth
bool g_turnWav = false;
const int kTurnKey = 72, kLookKey = 69;
bool g_lookOn = false;
float g_lastPitch = 0;
double g_lastPitchMove = 0;
double g_turnNoteOffAt = 0;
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
    if (g_turnCue && !g_turnWav) {
        SynthLevel(g_turnCue, settings.turnToneVolume / 100.0f, pan);
        SynthNoteOff(g_turnCue, kTurnKey);
        SynthBend(g_turnCue, semis / 12.0f);
        SynthNoteOn(g_turnCue, kTurnKey, 0.8f);
        g_turnNoteOffAt = Now() + 0.08;
    } else {
        Play(g_blip, settings.turnToneVolume / 100.0f, pan, rate);
    }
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

void NavInit()
{
    std::string wav = ModDir() + "sounds\\turn.wav";
    g_turnWav = GetFileAttributesA(wav.c_str()) != INVALID_FILE_ATTRIBUTES;
    g_blip = SoundLoad("turn", SoundSynthBlip);
    g_turnCue = SynthLoad("turn");
    g_lookCue = SynthLoad("look");
}

// The look tone: sounds while the view's pitch moves, higher the further up you look (an octave up
// looking straight up, an octave down straight down), and stops a moment after it settles.
static void LookTone(float pitch, double t)
{
    if (!g_lookCue) return;
    bool moving = fabsf(pitch - g_lastPitch) > 0.2f;
    g_lastPitch = pitch;
    if (moving) g_lastPitchMove = t;
    if (moving && settings.lookTone) {
        SynthLevel(g_lookCue, settings.lookToneVolume / 100.0f, 0);
        SynthBend(g_lookCue, -pitch / 89.0f);
        if (!g_lookOn) {
            SynthNoteOn(g_lookCue, kLookKey, 0.8f);
            g_lookOn = true;
            char buf[64];
            _snprintf_s(buf, _TRUNCATE, "look tone on at pitch %.0f", pitch);
            LogTo("nav.log", buf);
        }
    } else if (g_lookOn && t - g_lastPitchMove > 0.15) {
        SynthNoteOff(g_lookCue, kLookKey);
        g_lookOn = false;
        LogTo("nav.log", "look tone off");
    }
}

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
        if (g_lookOn) {
            SynthNoteOff(g_lookCue, kLookKey);
            g_lookOn = false;
        }
        return;
    }
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    double t = Now();
    if (g_turnNoteOffAt && t >= g_turnNoteOffAt) {
        SynthNoteOff(g_turnCue, kTurnKey);
        g_turnNoteOffAt = 0;
    }
    if (g_haveYaw) LookTone(pitch, t);
    else g_lastPitch = pitch;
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

bool NavGetAngles(float &pitch, float &yaw) { return GetAngles(pitch, yaw); }
bool NavInLevel() { return g_inLevel; }

void NavSetAngles(float pitch, float yaw)
{
    if (!g.engineClient) return;
    float a[3] = {pitch, yaw, 0};
    vcall<void, float *>(g.engineClient, vt::EngineClient_SetViewAngles, a);
}

} // namespace p2a
