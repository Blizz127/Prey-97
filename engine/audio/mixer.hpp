// Software mixer: positions, muffling, loops. No device and no SDL, so that all
// of it can be tested by looking at the samples it produces.
#pragma once
#include <array>
#include <vector>

#include "../core/world.hpp"

namespace prey {

constexpr int kSourceRate = 22050;  // mono samples, a usual rate in 1998
constexpr int kOutputRate = 44100;  // stereo

using Samples = std::vector<float>;
using SoundBank = std::array<Samples, kSoundCount>;

// Built-in versions of every sound, made from sines and noise.
Samples synthesize(Sound s);

class Mixer {
 public:
  explicit Mixer(SoundBank bank);

  // Takes the world's new sounds and moves the ones already playing. Not while mixing.
  void update(World& world);
  void mix(float* stereo, int frames);
  // One voice at a time, close to the ear. A new line takes the place of an unfinished one.
  void speak(Samples line) { line_ = std::move(line); lineAt_ = 0; }
  bool speaking() const { return lineAt_ < double(line_.size()); }
  size_t playing() const { return voices_.size(); }
  float volume{1};

 private:
  struct Voice {
    Sound sound{};
    float volume{1};
    bool own{};
    int sector{};
    V3 position;
    int loop{-1};      // -1: once. Otherwise which looping source this is
    bool alive{true};  // a loop whose source is gone fades out
    double at{};
    double speed{1};
    float left{}, right{}, wantLeft{}, wantRight{};
    float open{1}, wantOpen{1};  // 1: clear, less: muffled
    float held{};                // low-pass state
    bool fresh{true};
  };
  void place(Voice& v, const World& world);
  float jitter();

  SoundBank bank_;
  std::vector<Voice> voices_;
  Samples line_;
  double lineAt_{};
  float duck_{1};  // everything else steps back while someone speaks
  uint32_t seed_{1};
};

}  // namespace prey
