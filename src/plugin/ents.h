#pragma once
#include <stdint.h>

namespace p2a {

// Server entities (single player runs the server in this process). Fields are found by name through
// each class's data description map, as SAR does, so no per-field offsets are hard-coded.
struct Vec3 {
    float x, y, z;
};

bool EntsInit();          // VSERVERTOOLS001 in server.dll; call at load
bool EntsReady();         // the entity list was found
int EntsCount();          // slots in the list (0x2000)
void *EntAt(int index);   // null for an empty slot
void *EntFromHandle(uint32_t handle);
const char *EntClass(void *e); // "" when unknown
const char *EntName(void *e);  // targetname, "" when none
// Byte offset of a field by its name in the data map (base classes and embedded maps searched);
// -1 when the class has no such field. Cached per class.
int EntFieldOffset(void *e, const char *field);
bool EntOrigin(void *e, Vec3 &out);
// The player's eye: origin + view offset. False when there is no player.
bool EntPlayerEye(Vec3 &out);
void *EntFindByName(const char *name);
// Test aid: writes every data-map field of the first entity of a class, with its value, to fields.log.
void EntDumpFields(const char *classname);

template <typename T>
inline bool EntRead(void *e, const char *field, T &out)
{
    int off = EntFieldOffset(e, field);
    if (off < 0) return false;
    out = *reinterpret_cast<T *>(reinterpret_cast<char *>(e) + off);
    return true;
}

} // namespace p2a
