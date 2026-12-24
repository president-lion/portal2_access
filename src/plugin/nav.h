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
// Test hook: sets the view angles.
void NavSetAngles(float pitch, float yaw);

} // namespace p2a
