#include "voices.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace prey {
namespace {
// Moments of the story are always spoken about. In a fight, only now and then.
bool matters(Cue c) {
  switch (c) {
    case Cue::kStart: case Cue::kMines: case Cue::kBadlyHurt: case Cue::kDeath: case Cue::kReturn: case Cue::kClear: return true;
    default: return false;
  }
}
// Something that does not happen all the time is worth a word whenever nobody is talking.
bool rare(Cue c) { return int(c) >= int(Cue::kStreak); }
// What to say if nobody has written anything for this moment.
Cue instead(Cue c) { return c == Cue::kStreak || c == Cue::kHeadshot || c == Cue::kUpClose || c == Cue::kBlownUp ? Cue::kKill : c; }
constexpr float kPause = 7;     // seconds of silence before the next remark in a fight
constexpr float kPatience = 6;  // a remark about something longer ago is dropped
}  // namespace

VoiceScript parseVoices(std::istream& in, const std::string& source) {
  VoiceScript script;
  std::string text, set;
  for (int number = 1; std::getline(in, text); ++number) {
    text.resize(std::min(text.size(), text.find('#')));
    std::istringstream words(text);
    std::string kind, a, b;
    if (!(words >> kind)) continue;
    auto fail = [&](const std::string& why) { throw std::runtime_error(source + ":" + std::to_string(number) + ": " + why); };
    auto plainName = [&](const std::string& f) { if (f.find_first_of("/\\") != std::string::npos) fail("files are named without a folder"); };
    if (!(words >> a)) fail("expected a file");
    if (kind == "set") {
      set = a;
      continue;
    }
    if (kind == "sound") {
      if (!(words >> b)) fail("expected a file");
      plainName(b);
      if (std::find(kSoundNames.begin(), kSoundNames.end(), a) == kSoundNames.end()) fail("unknown sound " + a);
      script.sounds[a] = b;
      continue;
    }
    auto cue = std::find(kCueNames.begin(), kCueNames.end(), kind);
    if (cue == kCueNames.end()) fail("unknown moment " + kind);
    plainName(a);
    script.lines.push_back({Cue(cue - kCueNames.begin()), a, set});
  }
  return script;
}

std::map<std::string, std::string> parseCaptions(std::istream& in) {
  std::map<std::string, std::string> out;
  std::string line, name;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    if (!(words >> name) || name[0] == '#') continue;
    std::string rest;
    std::getline(words >> std::ws, rest);
    if (!rest.empty() && rest.back() == '\r') rest.pop_back();
    if (!rest.empty()) out[name] = rest;
  }
  return out;
}

float Narrator::random() {
  seed_ = seed_ * 1664525u + 1013904223u;
  return float(seed_ >> 16) / 65536.0f;
}

int Narrator::next(const std::vector<Cue>& cues, float elapsed, bool speaking) {
  if (speaking) quiet_ = 0;
  else quiet_ += elapsed;
  waited_ += elapsed;
  for (Cue c : cues) {
    if (pending_ && matters(wanted_) && !matters(c)) continue;
    if (!matters(c) && (speaking || quiet_ < (rare(c) ? kPause / 2 : kPause) || (!rare(c) && random() > .6f))) continue;
    pending_ = true;
    wanted_ = c;
    waited_ = 0;
  }
  // A short breath first, so that a line does not start in the middle of the shot.
  if (!pending_ || speaking || waited_ < .35f) return -1;
  pending_ = false;
  if (waited_ > kPatience) return -1;
  if (std::find(lines_.begin(), lines_.end(), wanted_) == lines_.end()) wanted_ = instead(wanted_);
  // The least used line for this moment, but not the same one twice running.
  int best = -1;
  float bestScore = 1e9f;
  for (size_t i = 0; i < lines_.size(); ++i) {
    if (lines_[i] != wanted_) continue;
    float score = float(said_[i]) + random() * .9f + (int(i) == last_ ? 100.0f : 0.0f);
    if (score < bestScore) { bestScore = score; best = int(i); }
  }
  if (best < 0) return -1;
  ++said_[size_t(best)];
  last_ = best;
  quiet_ = 0;
  return best;
}

}  // namespace prey
