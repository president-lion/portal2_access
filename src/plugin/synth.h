#pragma once

namespace p2a {

// Live-synthesized cues: CalmSynth patches (sounds\<name>.calmsynth) played by cuesynth.dll, CalmSynth's
// engine behind a C interface, inside the mod's mixer. Everything is optional: with no DLL or no patch,
// Synth() returns null and callers fall back.
struct SynthCue;

void SynthInit();     // loads cuesynth.dll; call before AudioInit
void SynthShutdown(); // after AudioShutdown
SynthCue *SynthLoad(const char *name);

// Control (main thread). Pitch is set through the pitch wheel; the cue patches use a 12 semitone
// bend range, so bend = semitones / 12.
void SynthNoteOn(SynthCue *c, int key, float velocity);
void SynthNoteOff(SynthCue *c, int key);
void SynthBend(SynthCue *c, float bend);
void SynthMacro(SynthCue *c, int index, float value);
void SynthLevel(SynthCue *c, float volume, float pan); // applied in the mixer

// A rhythm played on the mixer's thread, to the sample: steps (seconds from the loop's start, key,
// velocity, how long the key is held) repeating every `length` seconds, or once when `once`.
// Starting a loop replaces the cue's last one; stopping lets its held keys go.
struct SynthStep {
    double at;
    int key;
    float velocity;
    double gate;
};
void SynthLoop(SynthCue *c, const SynthStep *steps, int count, double length, bool once,
               SynthCue *syncWith = nullptr); // in time with another cue's loop, when it runs
void SynthLoopStop(SynthCue *c);
bool SynthLoopRunning(SynthCue *c);

// Mixer side (audio thread): adds each cue's next block into the stereo accumulator.
void SynthMixAll(float *interleaved, int frames);

} // namespace p2a
