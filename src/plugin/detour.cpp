#include "detour.h"
#include <string.h>
#include <vector>

namespace p2a {

uintptr_t FindPattern(const char *module, const char *pattern)
{
    HMODULE h = GetModuleHandleA(module);
    if (!h) return 0;
    auto dos = (IMAGE_DOS_HEADER *)h;
    auto nt = (IMAGE_NT_HEADERS *)((uint8_t *)h + dos->e_lfanew);
    std::vector<int> bytes;
    for (const char *p = pattern; *p;) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (*p == '?') {
            bytes.push_back(-1);
            while (*p == '?') p++;
        } else {
            bytes.push_back((int)strtoul(p, (char **)&p, 16));
        }
    }
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int s = 0; s < nt->FileHeader.NumberOfSections; s++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint8_t *start = (uint8_t *)h + sec->VirtualAddress;
        size_t size = sec->Misc.VirtualSize;
        size_t n = bytes.size();
        if (size < n) continue;
        for (size_t i = 0; i + n <= size; i++) {
            size_t k = 0;
            while (k < n && (bytes[k] < 0 || start[i + k] == (uint8_t)bytes[k])) k++;
            if (k == n) return (uintptr_t)(start + i);
        }
    }
    return 0;
}

void *Detour::Install(uintptr_t t, void *hook, int n)
{
    if (!t || n < 5 || n > 16) return nullptr;
    target = (uint8_t *)t;
    len = n;
    memcpy(saved, target, n);
    trampoline = (uint8_t *)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline) return nullptr;
    memcpy(trampoline, target, n);
    trampoline[n] = 0xE9;
    *(int32_t *)(trampoline + n + 1) = (int32_t)((target + n) - (trampoline + n + 5));
    DWORD old;
    if (!VirtualProtect(target, n, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    target[0] = 0xE9;
    *(int32_t *)(target + 1) = (int32_t)((uint8_t *)hook - (target + 5));
    for (int i = 5; i < n; i++) target[i] = 0x90;
    VirtualProtect(target, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, n);
    return trampoline;
}

void Detour::Remove()
{
    if (!target || !len) return;
    DWORD old;
    if (VirtualProtect(target, len, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(target, saved, len);
        VirtualProtect(target, len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, len);
    }
    // The trampoline is left allocated: a caller may still be inside it.
    target = nullptr;
    len = 0;
}

} // namespace p2a
