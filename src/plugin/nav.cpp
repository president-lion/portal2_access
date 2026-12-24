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
// Keyboard looking: the keys bound to +lookup and +lookdown, re-read every few seconds.
int g_lookUpVk = VK_UP, g_lookDownVk = VK_DOWN;
double g_lastBindCheck = -10;
bool g_heldUp = false, g_heldDown = false;
double g_lastKeyLook = 0;
const float kKeyLookSpeed = 90.0f; // degrees a second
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

static void CheckLookBinds(double t);
static void KeyLook(double t);

void NavTick()
{
    double now = Now();
    CheckLookBinds(now);
    if (!g_inLevel || GameUIVisible()) {
        g_heldUp = g_heldDown = false;
        g_lastKeyLook = now;
        g_haveYaw = false;
        if (g_lookOn) {
            SynthNoteOff(g_lookCue, kLookKey);
            g_lookOn = false;
        }
        return;
    }
    KeyLook(now);
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    double t = now;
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

// A Source key name ("UPARROW", "KP_8", "W") as a virtual key; 0 when unknown.
int KeyNameToVk(const char *n)
{
    if (!n || !*n) return 0;
    if (!n[1]) {
        char ch = n[0];
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return ch;
    }
    static const struct {
        const char *name;
        int vk;
    } names[] = {{"UPARROW", VK_UP},     {"DOWNARROW", VK_DOWN}, {"LEFTARROW", VK_LEFT}, {"RIGHTARROW", VK_RIGHT},
                 {"PGUP", VK_PRIOR},     {"PGDN", VK_NEXT},      {"HOME", VK_HOME},      {"END", VK_END},
                 {"INS", VK_INSERT},     {"DEL", VK_DELETE},     {"KP_8", VK_NUMPAD8},   {"KP_2", VK_NUMPAD2},
                 {"KP_UPARROW", VK_NUMPAD8}, {"KP_DOWNARROW", VK_NUMPAD2}, {"KP_PGUP", VK_NUMPAD9},
                 {"KP_PGDN", VK_NUMPAD3}, {"KP_HOME", VK_NUMPAD7}, {"KP_END", VK_NUMPAD1}, {"KP_5", VK_NUMPAD5},
                 {"KP_INS", VK_NUMPAD0}, {"KP_DEL", VK_DECIMAL}, {"SEMICOLON", VK_OEM_1}, {"[", VK_OEM_4},
                 {"]", VK_OEM_6},        {"'", VK_OEM_7},        {",", VK_OEM_COMMA},    {".", VK_OEM_PERIOD},
                 {"/", VK_OEM_2},        {"-", VK_OEM_MINUS},    {"=", VK_OEM_PLUS}};
    for (auto &e : names)
        if (_stricmp(n, e.name) == 0) return e.vk;
    return 0;
}

int NavBoundKey(const char *binding)
{
    if (!g.engineClient) return 0;
    return KeyNameToVk(vcall<const char *, const char *>(g.engineClient, vt::EngineClient_KeyLookupBinding, binding));
}

static void CheckLookBinds(double t)
{
    if (t - g_lastBindCheck < 3.0 || !g.engineClient) return;
    g_lastBindCheck = t;
    const char *up = vcall<const char *, const char *>(g.engineClient, vt::EngineClient_KeyLookupBinding, "+lookup");
    const char *down = vcall<const char *, const char *>(g.engineClient, vt::EngineClient_KeyLookupBinding, "+lookdown");
    int u = KeyNameToVk(up), d = KeyNameToVk(down);
    if (u != g_lookUpVk || d != g_lookDownVk) {
        char line[128];
        _snprintf_s(line, _TRUNCATE, "look keys: +lookup %s (vk %d), +lookdown %s (vk %d)", up ? up : "none", u,
                    down ? down : "none", d);
        LogTo("nav.log", line);
    }
    g_lookUpVk = u;
    g_lookDownVk = d;
}

void NavLookKey(int vk, bool down, bool modifiers)
{
    if (vk == 0) {
        g_heldUp = g_heldDown = false; // focus lost
        return;
    }
    if (down && modifiers) return;
    if (vk == g_lookUpVk) g_heldUp = down;
    if (vk == g_lookDownVk) g_heldDown = down;
}

static void KeyLook(double t)
{
    double dt = t - g_lastKeyLook;
    g_lastKeyLook = t;
    if (!(g_heldUp ^ g_heldDown) || ConsoleVisible()) return;
    if (dt > 0.05) dt = 0.05;
    float pitch, yaw;
    if (!GetAngles(pitch, yaw)) return;
    float p = pitch + (g_heldDown ? 1 : -1) * kKeyLookSpeed * (float)dt;
    p = p < -89 ? -89 : p > 89 ? 89 : p;
    if (p != pitch) NavSetAngles(p, yaw);
}
bool NavInLevel() { return g_inLevel; }

void NavSetAngles(float pitch, float yaw)
{
    if (!g.engineClient) return;
    float a[3] = {pitch, yaw, 0};
    vcall<void, float *>(g.engineClient, vt::EngineClient_SetViewAngles, a);
}

} // namespace p2a
