// Plays the mixer through SDL, and loads recorded sounds from WAV files.
#pragma once
#include <SDL3/SDL.h>

#include <string>

#include "mixer.hpp"

namespace prey {

// Uses <folder>/<name>.wav where it exists and the built-in sound elsewhere.
// `loaded` receives how many files were used. Unreadable files are reported.
SoundBank loadSounds(const std::string& folder, int& loaded);

class AudioPlayer {
 public:
  // Without a working sound device the game goes on in silence.
  AudioPlayer(SoundBank bank, float volume);
  ~AudioPlayer();
  AudioPlayer(const AudioPlayer&) = delete;
  AudioPlayer& operator=(const AudioPlayer&) = delete;

  void update(World& world);
  bool working() const { return stream_ != nullptr; }

 private:
  static void SDLCALL feed(void* self, SDL_AudioStream* stream, int needed, int total);
  Mixer mixer_;
  SDL_AudioStream* stream_{};
};

}  // namespace prey
