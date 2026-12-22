// Who says what, and when. Lines come from a game's voices.cfg; the recordings themselves may
// be missing, in which case nobody speaks. No SDL, so it can be tested.
#pragma once
#include <cstdint>
#include <istream>
#include <map>
#include <string>
#include <vector>

#include "../core/sound.hpp"

namespace prey {

struct VoiceScript {
  struct Line { Cue cue; std::string file, set; };  // set: which cast it belongs to
  std::vector<Line> lines;
  std::map<std::string, std::string> sounds;  // built-in sound name -> file that replaces it
};
// Lines of "<cue> <file>", "sound <name> <file>" and "set <name>" for the lines that follow. Throws std::runtime_error with the line.
VoiceScript parseVoices(std::istream& in, const std::string& source);

// What is said in each recording: lines of "<file without .wav> <words>", beside the recordings.
std::map<std::string, std::string> parseCaptions(std::istream& in);

// The same voice, `factor` times as long, at the same pitch.
std::vector<float> slower(const std::vector<float>& in, float factor);
// Somebody who is mostly machine.
std::vector<float> metallic(std::vector<float> in);
// How much longer a line should be: unhurried, but nothing that is slow already gets slower.
float unhurried(const std::string& words, const std::string& who, float seconds);

class Narrator {
 public:
  explicit Narrator(std::vector<Cue> lines = {}) : lines_(std::move(lines)), said_(lines_.size()) {}
  // What happened since the last call, and `elapsed` seconds. `speaking`: a line is still being
  // said. Returns the line to say now, or -1.
  int next(const std::vector<Cue>& cues, float elapsed, bool speaking);
  // Somebody tells the story now: whatever was about to be remarked is not worth saying any more.
  void hush() { pending_ = false; quiet_ = 0; }

 private:
  float random();
  std::vector<Cue> lines_;
  std::vector<int> said_;  // how often each line was used
  float quiet_{100};       // seconds since the last line ended
  int last_{-1};
  bool pending_{};
  Cue wanted_{};
  float waited_{};
  uint32_t seed_{7};
};

}  // namespace prey
