#pragma once

namespace p2a {

// Portal gun feedback: after each shot, says where the portal landed (colour, surface, distance,
// direction, height), or plays a dull thud and "No portal there" when it did not stick.
void PortalShotInit();
void PortalShotLevelStart();
void PortalShotTick();

} // namespace p2a
