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
  // For the lines of a level's story, which are read when they are needed.
  std::vector<std::string> folders;
  std::map<std::string, std::string> captions;
  std::string made;        // the folder whose new voices are used. Others are not mixed with them
  std::string cast;        // what was written down about them there
  float speed{1};          // of the new voices; the recordings of 1998 stay as they are
  bool recordingsFirst{};  // else a designed voice goes before the recordings of 1998
};
// The file for a line of the story, or nothing. `recording` tells whether it is one of 1998.
std::string storyFile(const Voices& v, const World::Spoken& line, bool& recording);
// How many of these lines there is a file for.
// Each file is looked for in all folders. Characters keep one voice: only lines of one set are
// used, `set` if it has any, else the first set in the script that has.
Voices loadVoices(const VoiceScript& script, const std::vector<std::string>& folders, std::string set, float speed = 1);

class AudioPlayer {
 public:
  // Without a working sound device the game goes on in silence.
  AudioPlayer(SoundBank bank, float volume, Voices voices = {});
  ~AudioPlayer();
  AudioPlayer(const AudioPlayer&) = delete;
  AudioPlayer& operator=(const AudioPlayer&) = delete;

  void update(World& world);
  void pause(bool still);
  bool working() const { return stream_ != nullptr; }

 private:
  static void SDLCALL feed(void* self, SDL_AudioStream* stream, int needed, int total);
  Mixer mixer_;
  Voices voices_;
  Narrator narrator_;
  Uint64 last_{};
  SDL_AudioStream* stream_{};
};

}  // namespace prey
