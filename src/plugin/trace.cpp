#include "trace.h"
#include "game.h"
#include "log.h"
#include <unordered_map>
#include "sdk.h"
#include <windows.h>
#include <string.h>

namespace p2a {

namespace {

struct alignas(16) VecA {
    float x, y, z, w;
};

struct alignas(16) Ray {
    VecA start;
    VecA delta;
    VecA startOffset;
    VecA extents;
    const void *worldAxisTransform;
    bool isRay;
    bool isSwept;
};

struct GameTrace {
    Vec3 startpos;
    Vec3 endpos;
    Vec3 normal;
    float dist;
    unsigned char type, signbits, pad[2];
    float fraction;
    int contents;
    unsigned short dispFlags;
    bool allsolid;
    bool startsolid;
    float fractionleftsolid;
    const char *surfaceName;
    short surfaceProps;
    unsigned short surfaceFlags;
    int hitgroup;
    short physicsbone;
    unsigned short worldSurfaceIndex;
    void *ent;
    int hitbox;
    char spare[32];
};

class Filter {
public:
    void *skip1 = nullptr, *skip2 = nullptr;
    virtual bool ShouldHitEntity(void *ent, int) { return ent != skip1 && ent != skip2; }
    virtual int GetTraceType() const { return 0; } // TRACE_EVERYTHING
};

typedef void(__fastcall *TraceRay_t)(void *self, void *edx, const Ray &ray, unsigned mask, Filter *filter, GameTrace *tr);

void *g_trace = nullptr;
TraceRay_t g_traceRay = nullptr;

bool SafeTrace(const Ray &ray, unsigned mask, Filter *f, GameTrace *tr)
{
    __try {
        g_traceRay(g_trace, nullptr, ray, mask, f, tr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace

bool TraceInit()
{
    HMODULE h = GetModuleHandleA("engine.dll");
    auto ci = h ? (CreateInterfaceFn)GetProcAddress(h, "CreateInterface") : nullptr;
    g_trace = ci ? ci("EngineTraceServer004", nullptr) : nullptr;
    if (!g_trace) {
        Log("trace: no EngineTraceServer004");
        return false;
    }
    g_traceRay = reinterpret_cast<TraceRay_t>((*reinterpret_cast<void ***>(g_trace))[5]);
    Log("trace: ready");
    return true;
}

bool TraceReady() { return g_traceRay != nullptr; }

bool Trace(const Vec3 &a, const Vec3 &b, const Vec3 *half, unsigned mask, void *ignore, TraceHit &out)
{
    if (!g_traceRay) return false;
    Ray ray = {};
    ray.start = {a.x, a.y, a.z, 0};
    ray.delta = {b.x - a.x, b.y - a.y, b.z - a.z, 0};
    if (half) ray.extents = {half->x, half->y, half->z, 0};
    ray.isRay = half == nullptr;
    ray.isSwept = true;
    Filter f;
    f.skip1 = EntAt(1);
    f.skip2 = ignore;
    GameTrace tr;
    memset(&tr, 0, sizeof tr);
    tr.fraction = 1;
    if (!SafeTrace(ray, mask, &f, &tr)) return false;
    out.fraction = tr.fraction;
    out.end = tr.endpos;
    out.normal = tr.normal;
    out.entity = tr.ent;
    out.contents = tr.contents;
    out.surfaceFlags = tr.surfaceFlags;
    out.startSolid = tr.startsolid;
    return true;
}

bool TraceLine(const Vec3 &a, const Vec3 &b, unsigned mask, void *ignore, TraceHit &out)
{
    return Trace(a, b, nullptr, mask, ignore, out);
}

bool TraceBox(const Vec3 &a, const Vec3 &b, const Vec3 &half, unsigned mask, TraceHit &out)
{
    return Trace(a, b, &half, mask, nullptr, out);
}

bool CanSee(const Vec3 &eye, const Vec3 &at, void *thing, unsigned mask)
{
    TraceHit h;
    if (!TraceLine(eye, at, mask, nullptr, h)) return true; // no trace: don't hide things
    if (h.fraction >= 0.999f || (thing && h.entity == thing)) return true;
    // Stopped close to the point: a portal on its wall, a button sunk in the floor.
    float dx = h.end.x - at.x, dy = h.end.y - at.y, dz = h.end.z - at.z;
    return dx * dx + dy * dy + dz * dz < 40 * 40;
}

namespace {
struct Sight {
    double checked = -1, seen = -100;
};
std::unordered_map<void *, Sight> g_sight;
} // namespace

bool Heard(void *thing, const Vec3 &eye, const Vec3 &at, float dist, unsigned mask)
{
    if (dist < 100 || !g_traceRay) return true;
    double t = Now();
    Sight &s = g_sight[thing];
    if (t - s.checked >= 0.15) {
        s.checked = t;
        if (CanSee(eye, at, thing, mask)) s.seen = t;
    }
    return t - s.seen < 2.0;
}

void HeardReset() { g_sight.clear(); }

bool PortalFits(const Vec3 &hit, const Vec3 &n)
{
    if (fabsf(n.z) >= 0.5f) return false;
    // The portal's up is world up laid onto the wall; right is across it.
    Vec3 u = {-n.x * n.z, -n.y * n.z, 1 - n.z * n.z};
    float ul = sqrtf(u.x * u.x + u.y * u.y + u.z * u.z);
    u = {u.x / ul, u.y / ul, u.z / ul};
    Vec3 r = {n.y * u.z - n.z * u.y, n.z * u.x - n.x * u.z, n.x * u.y - n.y * u.x};
    float plane = hit.x * n.x + hit.y * n.y + hit.z * n.z;
    const float xs[] = {-30, -15, 0, 15, 30}, ys[] = {-54, -36, -18, 0, 18, 36, 54};
    void *world = EntAt(0);
    for (float x : xs)
        for (float y : ys) {
            Vec3 p = {hit.x + r.x * x + u.x * y, hit.y + r.y * x + u.y * y, hit.z + r.z * x + u.z * y};
            Vec3 a = {p.x + n.x * 12, p.y + n.y * 12, p.z + n.z * 12}, b = {p.x - n.x * 4, p.y - n.y * 4, p.z - n.z * 4};
            TraceHit h;
            if (!TraceLine(a, b, kMaskShotPortal, nullptr, h)) return false;
            if (h.startSolid || h.fraction >= 1 || h.entity != world) return false;
            if ((h.surfaceFlags & 0x24) || (h.contents & 0x2)) return false;
            if (h.normal.x * n.x + h.normal.y * n.y + h.normal.z * n.z < 0.99f) return false;
            float d = h.end.x * n.x + h.end.y * n.y + h.end.z * n.z - plane;
            if (fabsf(d) > 2) return false;
        }
    return true;
}

} // namespace p2a
