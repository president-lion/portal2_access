#pragma once

namespace p2a {

void MenuInit();
void MenuTick();
// Writes the visible VGUI tree to logs\dump.log.
void MenuDump(const char *reason);
// Speaks everything readable on the current screen, top to bottom.
void MenuReadScreen();
// Escape was pressed: handles windows where the game ignores it. Returns true if handled.
bool MenuEscape();

} // namespace p2a
