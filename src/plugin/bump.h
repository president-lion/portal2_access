#pragma once

namespace p2a {

// Wall bumps: while you push a movement key into a wall, a kick from the wall's side, on contact and
// then every 0.7 s while you keep pushing.
void BumpInit();
void BumpTick();

} // namespace p2a
