#pragma once

namespace p2a {

// The Ctrl+M mod settings menu. While open it takes every key.
bool ModMenuIsOpen();
void ModMenuToggle();
void ModMenuKey(int vk, bool shift, bool repeat);

} // namespace p2a
