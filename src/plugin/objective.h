#pragma once

namespace p2a {

// The objective sound: while the map waits on the player to stand somewhere or look at something
// (an enabled ai_script_conditions with a player-to-target test), a pad plays from that target's
// direction. Nearer, it opens up: the low-pass rises and the chord grows F, C, G, B flat, high C.
void ObjectiveInit();
// Home: says what the objective pad is playing for and where it is from you.
void ObjectiveSayWhere();
// N: an acoustic guitar note at the pad's note, from where the objective is.
void ObjectiveLocate();
void ObjectiveSetMap(const char *map); // at LevelInit
void ObjectiveLevelStart();
void ObjectiveLevelEnd();
void ObjectiveTick();
void ObjectiveStop();
// The completion bell alone: F A C F A C strummed upward, from a direction (-1 left .. 1 right).
void ObjectiveBell(float pan, float volume);

} // namespace p2a
