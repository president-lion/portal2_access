#include "portalshot.h"
#include "ents.h"
#include "game.h"
#include "log.h"
#include "nav.h"
#include "settings.h"
#include "spatial.h"
#include "speech.h"
#include "synth.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace p2a {

namespace {

const int IN_ATTACK = 1 << 0, IN_ATTACK2 = 1 << 11;
const double kSettle = 0.45; // seconds after the shot before checking (the shot flies, then opens)
const float deg = 57.2957795f;

struct Snap {
    bool active = false;
    Vec3 at = {0, 0, 0};
    void *e = nullptr;
};

SynthCue *g_thud = nullptr;
std::vector<std::pair<int, void *>> g_portals;
double g_lastScan = 0, g_lastTick = 0;
int g_lastButtons = 0;
Snap g_before[2]; // blue, orange: the player's portal of that colour before the shot
Snap g_prev[2];   // as it was last tick: the gun places the portal in the same frame as the shot
int g_pending = -1;
double g_pendingAt = 0;

void Scan()
{
    g_portals.clear();
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (e && !strcmp(EntClass(e), "prop_portal")) g_portals.push_back({i, e});
    }
}

// The open portal of a colour fired by the player (the gun reuses one entity per colour).
Snap Current(int colour)
{
    Snap s;
    void *player = EntAt(1);
    for (auto &p : g_portals) {
        if (EntAt(p.first) != p.second) continue;
        bool orange = false, active = false;
        uint32_t h = 0xFFFFFFFF;
        EntRead(p.second, "m_bIsPortal2", orange);
        if ((int)orange != colour) continue;
        if (!EntRead(p.second, "m_hFiredByPlayer", h) || EntFromHandle(h) != player) continue;
        EntRead(p.second, "m_bActivated", active);
        s.e = p.second;
        s.active = active;
        EntOrigin(p.second, s.at);
        if (active) return s;
    }
    return s;
}

const char *Surface(void *portal)
{
    Vec3 ang = {0, 0, 0};
    EntRead(portal, "m_angAbsRotation", ang);
    float fz = -sinf(ang.x / deg);
    if (fz > 0.7f) return "floor";
    if (fz < -0.7f) return "ceiling";
    if (fabsf(fz) < 0.3f) return "wall";
    return "slope";
}

void Report(int colour)
{
    Scan(); // the gun may have just made the portal entity
    Snap now = Current(colour);
    const Snap &was = g_before[colour];
    float mx = now.at.x - was.at.x, my = now.at.y - was.at.y, mz = now.at.z - was.at.z;
    bool landed = now.active && (!was.active || now.e != was.e || mx * mx + my * my + mz * mz > 1);
    const char *name = colour ? "Orange" : "Blue";
    char line[200];
    if (!landed) {
        if (g_thud) {
            const SynthStep s[] = {{0, 29, 0.9f, 0.1}};
            SynthLevel(g_thud, settings.wallBumpVolume / 100.0f, 0);
            SynthLoop(g_thud, s, 1, 0.4, true);
        }
        Speak("No portal there.");
        _snprintf_s(line, _TRUNCATE, "portal shot: %s did not stick", name);
        LogTo("scan.log", line);
        return;
    }
    Vec3 eye;
    float pitch, yaw;
    if (!EntPlayerEye(eye) || !NavGetAngles(pitch, yaw)) return;
    Where w = Locate(eye, pitch, yaw, now.at);
    float dx = now.at.x - eye.x, dy = now.at.y - eye.y;
    float rel = yaw - atan2f(dy, dx) * deg; // degrees to the right
    while (rel < 0) rel += 360;
    while (rel >= 360) rel -= 360;
    static const char *dirs[] = {"ahead", "ahead right", "right", "behind right", "behind", "behind left", "left", "ahead left"};
    const char *dir = dirs[(int)((rel + 22.5f) / 45.0f) % 8];
    float metres = w.flat * 0.0254f, up = w.dz * 0.0254f;
    if (fabsf(up) >= 1.5f)
        _snprintf_s(line, _TRUNCATE, "%s portal: %s, %.0f metres %s, %.0f metres %s.", name, Surface(now.e), metres, dir, fabsf(up),
                    up > 0 ? "up" : "down");
    else
        _snprintf_s(line, _TRUNCATE, "%s portal: %s, %.0f metres %s.", name, Surface(now.e), metres, dir);
    Speak(line);
    char where[96];
    _snprintf_s(where, _TRUNCATE, " (at %.0f %.0f %.0f)", now.at.x, now.at.y, now.at.z);
    LogTo("scan.log", (std::string(line) + where).c_str());
}

} // namespace

void PortalShotInit() { g_thud = SynthLoad("kick"); }

void PortalShotLevelStart()
{
    g_lastScan = 0;
    g_pending = -1;
    g_lastButtons = 0;
    g_before[0] = g_before[1] = g_prev[0] = g_prev[1] = Snap();
}

void PortalShotTick()
{
    if (!EntsReady()) return;
    double t = Now();
    if (t - g_lastTick < 0.03) return;
    g_lastTick = t;
    if (!NavInLevel() || GameUIVisible()) {
        g_pending = -1;
        return;
    }
    Scan();
    void *player = EntAt(1);
    int buttons = 0;
    if (!player || !EntRead(player, "m_nButtons", buttons)) return;
    if (g_pending >= 0 && t - g_pendingAt >= kSettle) {
        Report(g_pending);
        g_pending = -1;
    }
    Snap prev[2] = {g_prev[0], g_prev[1]};
    g_prev[0] = Current(0);
    g_prev[1] = Current(1);
    int pressed = buttons & ~g_lastButtons;
    g_lastButtons = buttons;
    if (g_pending >= 0 || !(pressed & (IN_ATTACK | IN_ATTACK2))) return;
    // Only a gun that can fire that colour.
    uint32_t h = 0xFFFFFFFF;
    void *gun = EntRead(player, "m_hActiveWeapon", h) ? EntFromHandle(h) : nullptr;
    if (!gun || strcmp(EntClass(gun), "weapon_portalgun") != 0) return;
    int colour = (pressed & IN_ATTACK) ? 0 : 1;
    bool can = false;
    if (!EntRead(gun, colour ? "m_bCanFirePortal2" : "m_bCanFirePortal1", can) || !can) return;
    g_before[0] = prev[0];
    g_before[1] = prev[1];
    g_pending = colour;
    g_pendingAt = t;
}

} // namespace p2a
