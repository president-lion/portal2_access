#pragma once
#include <string>

namespace p2a {

// The mod's own sound output: a small mixer on the default Windows device (waveOut, shared, 44.1 kHz
// stereo). Silent test runs (-p2a_nospeech or -p2a_nosound) never open the device.
void AudioInit();
void AudioShutdown();

// A mono sound, synthesized or loaded from the user's WAV override in sounds\.
struct Sound;
// Loads sounds\<name>.wav if present, else uses the synthesized fallback (owned by the caller's static).
Sound *SoundLoad(const char *name, Sound *(*synth)());
Sound *SoundSynthBlip(); // short "bloop": sine with a small downward glide

// rate: playback speed (1 = as recorded; 2^(7/12) = a fifth up). pan: -1 left .. 1 right.
void Play(Sound *s, float volume, float pan, float rate);

} // namespace p2a
