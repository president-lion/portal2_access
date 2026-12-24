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

} // namespace p2a
