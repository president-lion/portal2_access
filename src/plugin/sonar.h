#pragma once

namespace p2a {

// The surface scan (F): a beam sweeps once all the way round you, clockwise from front left, at the
// height you look. Plain surfaces play a dark metallic lead, portalable ones a bright electrical
// buzz, louder the nearer the surface; each from where it lies relative to the way you faced when
// the scan began. F again stops it. Speed is a Ctrl+M setting.
void SonarInit();
void SonarTick();
bool SonarKey(int vk); // true when the key started or stopped a scan
void SonarStop();
// Test aid: every portalable spot in sight from the eye (a dense sweep), grouped, to logs\spots.log.
void SonarDumpSpots();

} // namespace p2a
