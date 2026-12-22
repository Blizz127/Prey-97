#include "voices.hpp"

#include <algorithm>
#include <cmath>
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

// Overlapping pieces are laid further apart. Each is taken from where, within a few milliseconds,
// it continues the wave of the piece before it best.
std::vector<float> slower(const std::vector<float>& in, float factor) {
  constexpr int kPiece = 882, kHop = kPiece / 2, kSearch = 200;  // 40 ms at 22 kHz
  if (std::abs(factor - 1) < .01f || in.size() < size_t(kPiece * 3)) return in;
  const int n = int(in.size());
  std::vector<float> out(size_t(float(n) * factor) + kPiece);
  int from = 0;
  for (int at = 0; at + kPiece < int(out.size()); at += kHop) {
    int want = int(float(at) / factor);
    if (want + kPiece + kSearch >= n) want = n - kPiece - kSearch - 1;
    int best = std::max(want, 0);
    if (at > 0) {
      const float* on = in.data() + std::min(from + kHop, n - kPiece);
      auto like = [&](int k, int step) {
        float sum = 0, own = 1e-6f;
        for (int i = 0; i < kHop; i += step) { sum += on[i] * in[size_t(k + i)]; own += in[size_t(k + i)] * in[size_t(k + i)]; }
        return sum / std::sqrt(own);
      };
      float score = -1e9f;
      const int middle = std::max(want, 0);
      for (int k = std::max(middle - kSearch, 0); k <= middle + kSearch; k += 4)
        if (float s = like(k, 4); s > score) { score = s; best = k; }
      const int rough = best;
      score = -1e9f;
      for (int k = std::max(rough - 3, 0); k <= std::min(rough + 3, n - kPiece); ++k)
        if (float s = like(k, 1); s > score) { score = s; best = k; }
    }
    for (int i = 0; i < kPiece; ++i) {
      float rise = i < kHop ? (at == 0 ? 1 : float(i) / kHop) : float(kPiece - i) / kHop;
      out[size_t(at + i)] += in[size_t(best + i)] * rise;
    }
    from = best;
  }
  out.resize(size_t(float(n) * factor));
  return out;
}

std::vector<float> metallic(std::vector<float> in) {
  std::vector<float> echo(170, 0.0f);  // a tin throat, 130 Hz
  for (size_t i = 0; i < in.size(); ++i) {
    const float ring = .55f + .45f * std::sin(float(i) * 6.2831853f * 47 / 22050);
    float& held = echo[i % echo.size()];
    held = in[i] * ring + held * .62f;
    in[i] = std::tanh(held * 1.1f);
  }
  return in;
}

float unhurried(const std::string& words, const std::string& who, float seconds) {
  const float want = .2f + float(words.size()) / (who == "elder" ? 11.0f : 14.5f);
  return std::clamp(want / std::max(seconds, .1f), 1.0f, 1.28f);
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
