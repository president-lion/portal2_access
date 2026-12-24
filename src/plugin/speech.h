#pragma once
#include <string>

namespace p2a {

// Speech through Prism (screen reader output). Never throws; safe before init and after shutdown.
// With -p2a_nospeech (used by the silent test runs) every line is logged but nothing is spoken.
void SpeechInit();
void SpeechShutdown();
// interrupt = cut off what is being said; queued lines follow it.
void Speak(const std::string &text, bool interrupt = true);
void SpeakQueued(const std::string &text);
void RepeatLast();
void StopSpeech();
const std::string &LastSpoken();

} // namespace p2a
