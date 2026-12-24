#pragma once

namespace p2a {

// Subtitles, sound captions, chapter titles / on-screen game messages, and chamber signs.
void CaptionsInit();
void CaptionsShutdown();
// Turns the game's caption system on as the settings need. Safe to call often.
void CaptionsApplyCvars();
void CaptionsLevelInit(const char *map);
// The player is in the level (new map, level change or loaded save).
void CaptionsPlayerActive();
void CaptionsTick();
// Caption history: back one line (older) or forward one line (newer).
void CaptionsHistory(int dir);
// True while a line of dialogue is on screen (its caption's duration), so cues can step back.
bool DialoguePlaying();

} // namespace p2a
