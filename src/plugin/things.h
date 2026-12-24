#pragma once

namespace p2a {

// Sounds for things in the chamber, each from its direction and louder nearer, the nearest of each:
// - regular cubes: a glass pad (C#4 G#4 D#5) while one is about and not held; picking one up blooms
//   the glass chord;
// - floor buttons not pressed: a pulse pluck in 16ths, G# C# D# C#; when one goes down, the chord;
// - open portals: blue a soft hum, orange a brighter one.
void ThingsInit();
void ThingsLevelStart();
void ThingsLevelEnd();
void ThingsTick();
// A portal you were stopped short of walking straight into: it needs a jump.
bool ThingsPortalNeedsJump(void *portal, const struct Vec3 &centre);

} // namespace p2a
