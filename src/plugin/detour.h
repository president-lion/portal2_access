#pragma once
#include <windows.h>
#include <stdint.h>

namespace p2a {

// Finds a byte pattern ("55 8B EC ? ?", ? = any byte) in a loaded module's code. 0 if absent.
uintptr_t FindPattern(const char *module, const char *pattern);

// A minimal inline hook: the first `len` bytes of `target` (whole instructions, none of them
// relative jumps or calls) are moved to a trampoline and replaced by a jump to `hook`.
struct Detour {
    uint8_t *target = nullptr;
    uint8_t *trampoline = nullptr;
    uint8_t saved[16] = {};
    int len = 0;
    // Returns the trampoline (call it to run the original), or nullptr on failure.
    void *Install(uintptr_t target, void *hook, int len);
    void Remove();
};

} // namespace p2a
