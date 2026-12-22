// Stand-in sounds, so that the game is complete without any audio files.
#include <algorithm>
#include <cmath>

#include "mixer.hpp"

namespace prey {
namespace {

constexpr float kTau = 6.283185307f;

struct Noise {
  uint32_t seed;
  float held{};
  float white() {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 16) / 32768.0f - 1;
  }
  // One-pole low-pass; `cut` is roughly the frequency in Hz.
  float low(float cut) { return held += (white() - held) * std::min(1.0f, cut * kTau / kSourceRate); }
};

float tone(float phase) { return std::sin(phase * kTau); }
float fade(float t, float rate) { return std::exp(-t * rate); }
float rise(float t, float over) { return std::min(t / over, 1.0f); }
// The phase of a tone gliding exponentially from one pitch to another.
float glide(float t, float from, float to, float rate) { return to * t + (from - to) * (1 - std::exp(-rate * t)) / rate; }

template <class F>
Samples make(float seconds, F f) {
  Samples s(size_t(seconds * kSourceRate));
  float peak = 1e-6f;
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] = f(float(i) / kSourceRate);
    peak = std::max(peak, std::abs(s[i]));
  }
  size_t tail = std::min<size_t>(s.size() / 4, 400);
  for (size_t i = 0; i < s.size(); ++i) {
    s[i] *= 0.9f / peak;
    if (s.size() - i < tail) s[i] *= float(s.size() - i) / float(tail);
  }
  return s;
}

// Loops: the end is blended into the beginning, so there is no seam.
template <class F>
Samples makeLoop(float seconds, F f) {
  size_t n = size_t(seconds * kSourceRate), blend = n / 4;
  Samples s(n);
  float peak = 1e-6f;
  std::vector<float> raw(n + blend);
  for (size_t i = 0; i < raw.size(); ++i) raw[i] = f(float(i) / kSourceRate);
  for (size_t i = 0; i < n; ++i) {
    float a = i < blend ? float(i) / float(blend) : 1;
    s[i] = raw[i] * std::sqrt(a) + (i < blend ? raw[n + i] * std::sqrt(1 - a) : 0);
    peak = std::max(peak, std::abs(s[i]));
  }
  for (float& x : s) x *= 0.9f / peak;
  return s;
}

}  // namespace

Samples synthesize(Sound sound) {
  Noise a{uint32_t(sound) * 77u + 5u}, b{uint32_t(sound) * 131u + 9u};
  auto click = [&](float t, float at, float rate) { return t < at ? 0.0f : a.white() * fade(t - at, rate); };
  switch (sound) {
    case Sound::kShot: return make(0.7f, [&](float t) { return a.white() * fade(t, 45) + b.low(900) * 3 * fade(t, 9) + tone(glide(t, 170, 45, 25)) * fade(t, 14); });
    case Sound::kPulse: return make(0.32f, [&](float t) { return tone(glide(t, 900, 110, 16)) * fade(t, 11) + .5f * tone(glide(t, 1810, 230, 16)) * fade(t, 16) + b.low(2600) * 1.6f * fade(t, 30) + tone(glide(t, 130, 50, 30)) * fade(t, 15); });
    case Sound::kSwitch: return make(0.4f, [&](float t) { return a.low(1200) * std::sin(std::min(t / .2f, 1.0f) * 3.14159f) + click(t, .24f, 80) + click(t, .3f, 110) * .6f; });
    case Sound::kReload: return make(1.6f, [&](float t) { float s = click(t, .1f, 60) + click(t, 1.35f, 45) * 1.3f; for (int i = 0; i < 6; ++i) s += click(t, .35f + .14f * float(i), 120) * .5f; return s; });
    case Sound::kHitWall: return make(0.3f, [&](float t) { return a.white() * fade(t, 60) + tone(glide(t, 2600, 1500, 12)) * fade(t, 22) * .35f; });
    case Sound::kHitFlesh: return make(0.25f, [&](float t) { return a.low(700) * 4 * fade(t, 25) + tone(glide(t, 160, 70, 30)) * fade(t, 22); });
    case Sound::kCharge: return make(0.42f, [&](float t) { return (tone(300 * t + 900 * t * t) + .4f * tone(604 * t + 1800 * t * t)) * rise(t, .35f); });
    case Sound::kBolt: return make(0.4f, [&](float t) { return tone(glide(t, 1300, 180, 11)) * fade(t, 8) + a.white() * fade(t, 40) * .4f; });
    case Sound::kBoltHit: return make(0.45f, [&](float t) { return b.low(1800) * 2 * fade(t, 12) + tone(glide(t, 700, 90, 18)) * fade(t, 11); });
    case Sound::kGuardAlert: return make(0.5f, [&](float t) { float f = t < .2f ? 190.0f : 260.0f; return (tone(f * t) + .6f * tone(2 * f * t) + .5f * tone(3.02f * f * t)) * rise(t, .02f) * (t < .2f ? 1 : fade(t - .2f, 6)) * (1 + .5f * tone(31 * t)); });
    case Sound::kGuardPain: return make(0.35f, [&](float t) { float p = glide(t, 310, 170, 8); return (tone(p) + .6f * tone(2 * p) + a.low(1500)) * rise(t, .01f) * fade(t, 8); });
    case Sound::kGuardDeath: return make(1.1f, [&](float t) { float p = glide(t, 280, 70, 2.5f); return (tone(p) + .6f * tone(2.01f * p) + a.low(900) * 1.5f) * rise(t, .02f) * fade(t, 3) + (t > .75f ? b.low(300) * 6 * fade(t - .75f, 14) : 0); });
    case Sound::kHurt: return make(0.3f, [&](float t) { float p = glide(t, 220, 130, 9); return (tone(p) + .5f * tone(2 * p) + a.low(1000)) * rise(t, .01f) * fade(t, 9); });
    case Sound::kDeath: return make(1.6f, [&](float t) { float p = glide(t, 210, 45, 1.6f); return (tone(p) + .5f * tone(2 * p) + a.low(500) * 2) * fade(t, 2); });
    case Sound::kHeartbeat: return make(0.42f, [&](float t) { auto thump = [](float u) { return u < 0 ? 0.0f : tone(glide(u, 95, 42, 18)) * fade(u, 17); }; return thump(t) + .7f * thump(t - .17f); });
    case Sound::kStep: return make(0.16f, [&](float t) { return a.low(500) * 3 * fade(t, 35) + b.white() * fade(t, 120) * .3f; });
    case Sound::kJump: return make(0.22f, [&](float t) { return a.low(800) * rise(t, .03f) * fade(t, 16); });
    case Sound::kLand: return make(0.3f, [&](float t) { return a.low(350) * 4 * fade(t, 20) + tone(glide(t, 90, 45, 20)) * fade(t, 18); });
    case Sound::kCross: return make(0.6f, [&](float t) { return a.low(400 + 2500 * t) * std::sin(t / .6f * 3.14159f) * 2 + tone(glide(t, 90, 240, 5)) * std::sin(t / .6f * 3.14159f) * .5f; });
    case Sound::kMineThrow: return make(0.28f, [&](float t) { return a.low(1500) * std::sin(t / .28f * 3.14159f); });
    case Sound::kMineLand: return make(0.35f, [&](float t) { return a.white() * fade(t, 70) + tone(880 * t) * fade(t, 18) * .6f + tone(1320 * t) * fade(t, 22) * .3f; });
    case Sound::kRipOpen: return make(1.1f, [&](float t) { return tone(glide(t, 50, 420, 2)) * rise(t, .05f) * fade(t, 3) + a.low(3000) * fade(t, 5) + tone(glide(t, 75, 640, 2)) * fade(t, 4) * .5f; });
    case Sound::kRipClose: return make(0.7f, [&](float t) { return tone(glide(t, 460, 40, 5)) * fade(t, 4) + a.low(2000) * fade(t, 9); });
    case Sound::kBreak: return make(0.9f, [&](float t) { float s = a.low(1600) * 3 * fade(t, 9); for (int i = 0; i < 7; ++i) s += click(t, .06f * float(i * i % 11), 55) * .6f; return s; });
    case Sound::kExplosion: return make(2.6f, [&](float t) { return b.low(420) * 9 * rise(t, .004f) * fade(t, 2.2f) + a.white() * fade(t, 18) + tone(glide(t, 95, 24, 5)) * 2 * fade(t, 2.6f) + a.low(1400) * 2 * fade(t, 5); });
    case Sound::kDoor: return make(0.75f, [&](float t) { return click(t, .01f, 70) + tone(glide(t, 330, 520, 3) + .3f * tone(17 * t)) * std::sin(t / .75f * 3.14159f) * .18f + a.low(260) * 2 * fade(t, 6); });
    case Sound::kSwing: return make(0.28f, [&](float t) { return a.low(1300) * 2 * std::sin(t / .28f * 3.14159f); });
    case Sound::kPickup: return make(0.35f, [&](float t) { return click(t, .0f, 90) + (tone(660 * t) + .5f * tone(990 * t)) * fade(t, 13) * .5f; });
    case Sound::kHeal: return make(0.3f, [&](float t) { return tone(glide(t, 420, 560, 6)) * std::sin(t / .3f * 3.14159f) * .5f + b.low(900) * fade(t, 10); });
    case Sound::kLocked: return make(0.3f, [&](float t) { return click(t, .0f, 80) + click(t, .11f, 90) * .8f + a.low(500) * 2 * fade(t, 30); });
    case Sound::kBeastRoar: return make(1.1f, [&](float t) { float p = glide(t, 150, 72, 1.8f); return (tone(p) + .7f * tone(1.51f * p) + .5f * tone(2.02f * p)) * (1 + .6f * tone(38 * t)) * rise(t, .06f) * fade(t, 2.6f) + a.low(800) * 3 * rise(t, .05f) * fade(t, 3.5f); });
    case Sound::kBeastBite: return make(0.4f, [&](float t) { float p = glide(t, 190, 90, 6); return tone(p) * (1 + tone(47 * t)) * fade(t, 9) + click(t, .13f, 60) * 1.4f + a.low(1500) * fade(t, 14); });
    case Sound::kBeastPain: return make(0.45f, [&](float t) { float p = glide(t, 420, 160, 5); return (tone(p) + .5f * tone(1.5f * p) + a.low(1700)) * rise(t, .01f) * fade(t, 7); });
    case Sound::kBeastDeath: return make(1.4f, [&](float t) { float p = glide(t, 260, 45, 1.9f); return (tone(p) + .6f * tone(1.5f * p)) * (1 + .5f * tone(29 * t)) * fade(t, 2.4f) + a.low(600) * 2 * fade(t, 3); });
    case Sound::kShip: return makeLoop(3, [&](float t) { return tone(41 * t + .8f * tone(1.3333f * t)) + .5f * tone(82 * t) + a.low(260) * 1.1f + .18f * tone(410 * t + 2 * tone(2 * t)); });
    case Sound::kRipHum: return makeLoop(3, [&](float t) { return tone(55 * t) + .6f * tone(82.6f * t) + .35f * tone(165.4f * t + .3f * tone(.7f * t)) + a.low(500) * .5f; });
    case Sound::kAmbience: return makeLoop(8, [&](float t) { return a.low(110) * 5 * (1 + .4f * tone(.13f * t)) + .22f * tone(41 * t) + .12f * tone(61.7f * t) * (1 + tone(.21f * t)); });
    case Sound::kCount: break;
  }
  return {};
}

}  // namespace prey
