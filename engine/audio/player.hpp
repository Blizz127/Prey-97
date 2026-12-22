// Plays the mixer through SDL, and loads recorded sounds from WAV files.
#pragma once
#include <SDL3/SDL.h>

#include <string>

#include "mixer.hpp"
#include "voices.hpp"

namespace prey {

// Uses the recording that the script names, else <folder>/<name>.wav, else the built-in sound.
// `loaded` receives how many files were used. Unreadable files are reported.
SoundBank loadSounds(const std::string& folder, int& loaded, const VoiceScript& script = {}, const std::vector<std::string>& recordings = {});
// At kSourceRate. Empty, with a warning, if the file cannot be used.
Samples loadWav(const std::string& path);

// Spoken lines, ready to play. Lines whose file is missing are left out.
struct Voices {
  std::string set;
  std::vector<Cue> cues;
  std::vector<Samples> lines;
};
// Each file is looked for in all folders. Characters keep one voice: only lines of one set are
// used, `set` if it has any, else the first set in the script that has.
Voices loadVoices(const VoiceScript& script, const std::vector<std::string>& folders, std::string set);

class AudioPlayer {
 public:
  // Without a working sound device the game goes on in silence.
  AudioPlayer(SoundBank bank, float volume, Voices voices = {});
  ~AudioPlayer();
  AudioPlayer(const AudioPlayer&) = delete;
  AudioPlayer& operator=(const AudioPlayer&) = delete;

  void update(World& world);
  bool working() const { return stream_ != nullptr; }

 private:
  static void SDLCALL feed(void* self, SDL_AudioStream* stream, int needed, int total);
  Mixer mixer_;
  std::vector<Samples> lines_;
  Narrator narrator_;
  Uint64 last_{};
  SDL_AudioStream* stream_{};
};

}  // namespace prey
