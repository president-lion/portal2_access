#pragma once

namespace p2a {

// Facing and looking: the turn tone, pitch steps and the facing readout.
void NavInit();
void NavLevelStart(); // the player is in a level
void NavLevelEnd();
void NavTick();
void NavPitchStep(int dir); // -1 = up a step, 1 = down a step (45 degree grid)
void NavSayFacing();
bool NavGetAngles(float &pitch, float &yaw);
bool NavInLevel();
// Keyboard looking. Portal 2 ignores +lookup/+lookdown while mouse look is on (always, by default),
// so the mod turns the view itself while the keys bound to them are held. From the window proc.
void NavLookKey(int vk, bool down, bool modifiers);
// The virtual key bound to a game command ("+use"), 0 when none or not a keyboard key.
int NavBoundKey(const char *binding);
int KeyNameToVk(const char *sourceKeyName);
// Test hook: sets the view angles.
void NavSetAngles(float pitch, float yaw);

} // namespace p2a
