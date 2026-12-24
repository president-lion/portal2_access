#pragma once

namespace p2a {

// Sound markers for the smaller objectives, each from its direction and louder nearer:
// - things you use (pedestal and wall buttons, cores you can pick up): a plucked bell beat at 120 BPM,
//   F4 F5 F4 F5; pressing Use on one stops it and rings the completion bell;
// - open test chamber doors: a soft "da da" pluck; walking through rings the completion bell.
// Only the nearest of each plays. Both step back while dialogue is on screen.
void MarkersInit();
void MarkersSetMap(const char *map); // at LevelInit
void MarkersLevelStart();
void MarkersLevelEnd();
void MarkersTick();
// From the window proc: a key went down (no modifiers), to catch the key bound to +use.
void MarkersKey(int vk);

} // namespace p2a
