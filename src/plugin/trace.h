#pragma once
#include "ents.h"

namespace p2a {

// Ray traces through the server's IEngineTrace (EngineTraceServer004 in engine.dll, TraceRay at
// vtable 5, as SAR uses on this build). The player is never hit.
bool TraceInit();
bool TraceReady();

struct TraceHit {
    float fraction; // 1 = nothing in the way
    Vec3 end;
    Vec3 normal;
    void *entity;   // what was hit (the world entity for brushes)
    int contents;
    unsigned short surfaceFlags; // SURF_*: 0x20 no portal, 0x4 sky
    bool startSolid;
};
const unsigned kMaskShotPortal = 0x1 | 0x4000 | 0x2 | 0x2000000; // MASK_SHOT_PORTAL: what a portal shot hits

// Masks (Source contents flags).
const unsigned kMaskSolid = 0x1 | 0x4000 | 0x2 | 0x2000000 | 0x8;               // MASK_SOLID
const unsigned kMaskPlayerSolid = kMaskSolid | 0x10000;                         // + player clip
const unsigned kMaskVisible = 0x1 | 0x4000 | 0x80 | 0x2000;                     // MASK_VISIBLE

// A line from a to b; `ignore` (besides the player) may be null.
bool TraceLine(const Vec3 &a, const Vec3 &b, unsigned mask, void *ignore, TraceHit &out);
// A box (half sizes `half`) swept from a to b.
bool TraceBox(const Vec3 &a, const Vec3 &b, const Vec3 &half, unsigned mask, TraceHit &out);
// True when nothing solid stands between the eye and the point (or the thing itself is hit first).
bool CanSee(const Vec3 &eye, const Vec3 &at, void *thing, unsigned mask = kMaskVisible);
// Whether a thing should be heard: in this area (a clear line from the eye through which you could
// reach it: walls, glass and grates all block) now or within the last 2 s, or very near (100 units).
// Things in other rooms, behind glass or through a portal stay quiet. Each thing is traced at most
// every 0.15 s. Pass kMaskVisible to hear things seen through glass too.
bool Heard(void *thing, const Vec3 &eye, const Vec3 &at, float dist, unsigned mask = kMaskSolid);
void HeardReset(); // at level change
// Would a whole portal (64 wide, 112 tall) fit on this wall around `hit`: every sample point over
// the portal's area lies on the same flat, portalable world surface, with nothing sticking out in
// front. Walls only (|normal.z| < 0.5).
bool PortalFits(const Vec3 &hit, const Vec3 &normal);

} // namespace p2a
