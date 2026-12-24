#pragma once
#include "ents.h"
#include <math.h>

namespace p2a {

// Where something is from the player's eye and view: distance, flat distance, height difference,
// angle off the view, and pan (-1 left .. 1 right; Source yaw grows to the left).
struct Where {
    float dist, flat, dz, off, pan;
};

inline Where Locate(const Vec3 &eye, float pitch, float yaw, const Vec3 &at)
{
    const float deg = 57.2957795f;
    Where w;
    float dx = at.x - eye.x, dy = at.y - eye.y, dz = at.z - eye.z;
    w.flat = sqrtf(dx * dx + dy * dy);
    w.dist = sqrtf(dx * dx + dy * dy + dz * dz);
    w.dz = dz;
    float cp = cosf(-pitch / deg), sp = sinf(-pitch / deg);
    float vx = cp * cosf(yaw / deg), vy = cp * sinf(yaw / deg), vz = sp;
    float dot = w.dist > 0.01f ? (vx * dx + vy * dy + vz * dz) / w.dist : 1;
    w.off = acosf(dot < -1 ? -1 : dot > 1 ? 1 : dot) * deg;
    float rel = (atan2f(dy, dx) * deg - yaw) / deg;
    w.pan = w.flat > 1 ? -sinf(rel) : 0;
    return w;
}

// The middle of an entity's bounds in the world (brush entities have origin 0).
inline bool EntCentre(void *e, Vec3 &out)
{
    Vec3 o, mn = {0, 0, 0}, mx = {0, 0, 0};
    if (!EntOrigin(e, o)) return false;
    EntRead(e, "m_vecMins", mn);
    EntRead(e, "m_vecMaxs", mx);
    out = {o.x + (mn.x + mx.x) / 2, o.y + (mn.y + mx.y) / 2, o.z + (mn.z + mx.z) / 2};
    return true;
}

// A cue's level by distance: full at 0, a fifth of it at the edge of its range.
inline float DistanceLevel(float volume, float dist, float range)
{
    float k = 1 - dist / range;
    return volume * (0.2f + 0.8f * (k < 0 ? 0 : k));
}

} // namespace p2a
