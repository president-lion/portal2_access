#include "ents.h"
#include "log.h"
#include "sdk.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>

namespace p2a {

namespace {

struct datamap_t;
struct typedescription_t {
    int fieldType;
    const char *fieldName;
    int fieldOffset;
    unsigned short fieldSize;
    short flags;
    const char *externalName;
    void *pSaveRestoreOps;
    void *inputFunc;
    datamap_t *td;
    int fieldSizeInBytes;
    typedescription_t *override_field;
    int override_count;
    float fieldTolerance;
    int flatOffset[2];
    unsigned short flatGroup;
};
static_assert(sizeof(typedescription_t) == 60, "typedescription_t layout");

struct datamap_t {
    typedescription_t *dataDesc;
    int dataNumFields;
    const char *dataClassName;
    datamap_t *baseMap;
};

struct CEntInfo {
    void *m_pEntity;
    int m_SerialNumber;
    void *m_pPrev, *m_pNext;
    void *unk1, *unk2;
};

const int kFieldEmbedded = 10;
const int kNumEntries = 0x2000;
const int kGetDataDescMap = 11;   // CBaseEntity vtable (SAR, Portal 2 Windows)
const int kGetIServerEntity = 1;  // IServerTools
const int kEntPtrArrayAt = 61;    // inside GetIServerEntity: the address of the CEntInfo array

CEntInfo *g_list = nullptr;
std::unordered_map<const datamap_t *, std::unordered_map<std::string, int>> g_fields;

bool Readable(const void *p, size_t n)
{
    MEMORY_BASIC_INFORMATION mi;
    if (!p || !VirtualQuery(p, &mi, sizeof mi)) return false;
    if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (const char *)p + n <= (const char *)mi.BaseAddress + mi.RegionSize;
}

void Walk(const datamap_t *dm, int base, std::unordered_map<std::string, int> &out, int depth)
{
    for (; dm && depth < 32; dm = dm->baseMap, depth++) {
        for (int i = 0; i < dm->dataNumFields; i++) {
            const typedescription_t &f = dm->dataDesc[i];
            if (!f.fieldName) continue;
            if (!out.count(f.fieldName)) out[f.fieldName] = base + f.fieldOffset;
            if (f.fieldType == kFieldEmbedded && f.td) Walk(f.td, base + f.fieldOffset, out, depth + 1);
        }
    }
}

bool SafeWalk(const datamap_t *dm, std::unordered_map<std::string, int> *m)
{
    __try {
        Walk(dm, 0, *m, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const datamap_t *MapOf(void *e)
{
    if (!e) return nullptr;
    __try {
        return vcall<const datamap_t *>(e, kGetDataDescMap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

} // namespace

bool EntsInit()
{
    HMODULE h = GetModuleHandleA("server.dll");
    if (!h) {
        Log("ents: server.dll not loaded");
        return false;
    }
    auto ci = (CreateInterfaceFn)GetProcAddress(h, "CreateInterface");
    void *tools = ci ? ci("VSERVERTOOLS001", nullptr) : nullptr;
    if (!tools) {
        Log("ents: no VSERVERTOOLS001");
        return false;
    }
    const uint8_t *fn = (*reinterpret_cast<const uint8_t ***>(tools))[kGetIServerEntity];
    if (!Readable(fn + kEntPtrArrayAt, 4)) return false;
    CEntInfo *list = *reinterpret_cast<CEntInfo *const *>(fn + kEntPtrArrayAt);
    if (!Readable(list, sizeof(CEntInfo) * kNumEntries)) {
        Log("ents: entity list pointer %p not readable", list);
        return false;
    }
    g_list = list;
    Log("ents: entity list at %p", list);
    return true;
}

bool EntsReady() { return g_list != nullptr; }
int EntsCount() { return g_list ? kNumEntries : 0; }

void *EntAt(int i)
{
    if (!g_list || i < 0 || i >= kNumEntries) return nullptr;
    return g_list[i].m_pEntity;
}

void *EntFromHandle(uint32_t h)
{
    if (!g_list || h == 0xFFFFFFFF) return nullptr;
    int i = h & 0xFFFF;
    if (i >= kNumEntries) return nullptr;
    if ((uint32_t)g_list[i].m_SerialNumber != (h >> 16)) return nullptr;
    return g_list[i].m_pEntity;
}

static int SlowFieldOffset(const void *dmv, const char *field);

int EntFieldOffset(void *e, const char *field)
{
    const datamap_t *dm = MapOf(e);
    if (!dm) return -1;
    // Callers pass string literals, so the pointer is a key that needs no hashing of the text.
    static std::unordered_map<const datamap_t *, std::unordered_map<const char *, int>> quick;
    auto &q = quick[dm];
    auto qi = q.find(field);
    if (qi != q.end()) return qi->second;
    int found = SlowFieldOffset(dm, field);
    q[field] = found;
    return found;
}

static int SlowFieldOffset(const void *dmv, const char *field)
{
    const datamap_t *dm = (const datamap_t *)dmv;
    auto it = g_fields.find(dm);
    if (it == g_fields.end()) {
        if (!SafeWalk(dm, &g_fields[dm])) Log("ents: data map walk failed for %p", dm);
        it = g_fields.find(dm);
    }
    auto f = it->second.find(field);
    return f == it->second.end() ? -1 : f->second;
}

static const char *StringField(void *e, const char *field)
{
    const char *s = nullptr;
    if (!EntRead(e, field, s) || !s) return "";
    return Readable(s, 1) ? s : "";
}

const char *EntClass(void *e) { return StringField(e, "m_iClassname"); }
const char *EntName(void *e) { return StringField(e, "m_iName"); }

bool EntOrigin(void *e, Vec3 &out) { return e && EntRead(e, "m_vecAbsOrigin", out); }

bool EntPlayerEye(Vec3 &out)
{
    void *p = EntAt(1);
    if (!p || strcmp(EntClass(p), "player") != 0) return false;
    Vec3 o, v = {0, 0, 64};
    if (!EntOrigin(p, o)) return false;
    EntRead(p, "m_vecViewOffset", v);
    out = {o.x + v.x, o.y + v.y, o.z + v.z};
    return true;
}

static void DumpMap(void *e, const datamap_t *dm, int base, FILE *f, int depth)
{
    for (; dm && depth < 16; dm = dm->baseMap) {
        fprintf(f, "  -- %s\n", dm->dataClassName ? dm->dataClassName : "?");
        for (int i = 0; i < dm->dataNumFields; i++) {
            const typedescription_t &d = dm->dataDesc[i];
            if (!d.fieldName) continue;
            const char *p = (const char *)e + base + d.fieldOffset;
            fprintf(f, "  %-40s type %2d off %5d", d.fieldName, d.fieldType, base + d.fieldOffset);
            switch (d.fieldType) {
            case 1: case 16: fprintf(f, " = %g", *(const float *)p); break;
            case 5: case 13: case 17: fprintf(f, " = %d (0x%x)", *(const int *)p, *(const int *)p); break;
            case 6: fprintf(f, " = %d", *(const bool *)p); break;
            case 7: fprintf(f, " = %d", *(const short *)p); break;
            case 2: case 18: case 19: {
                const char *str = *(const char *const *)p;
                fprintf(f, " = \"%s\"", str && Readable(str, 1) ? str : "");
                break;
            }
            case 3: case 15: fprintf(f, " = %g %g %g", ((const float *)p)[0], ((const float *)p)[1], ((const float *)p)[2]); break;
            }
            fprintf(f, "\n");
            if (d.fieldType == kFieldEmbedded && d.td) DumpMap(e, d.td, base + d.fieldOffset, f, depth + 1);
        }
    }
}

static bool SafeDump(void *e, const datamap_t *dm, FILE *f)
{
    __try {
        DumpMap(e, dm, 0, f, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void EntDumpFields(const char *classname)
{
    std::string path = ModDir() + "logs\\fields.log";
    FILE *f = fopen(path.c_str(), "a");
    if (!f) return;
    int n = 0;
    for (int i = 0; i < kNumEntries && n < 3; i++) {
        void *e = EntAt(i);
        if (!e || _stricmp(EntClass(e), classname) != 0) continue;
        n++;
        fprintf(f, "== %s slot %d name \"%s\"\n", classname, i, EntName(e));
        if (!SafeDump(e, MapOf(e), f)) fprintf(f, "  (fault)\n");
    }
    if (!n) fprintf(f, "== %s: none\n", classname);
    fclose(f);
}

void *EntFindByName(const char *name)
{
    if (!name || !*name) return nullptr;
    for (int i = 0; i < kNumEntries; i++) {
        void *e = EntAt(i);
        if (e && _stricmp(EntName(e), name) == 0) return e;
    }
    return nullptr;
}

} // namespace p2a
