#include "mixer.hpp"

#include <algorithm>
#include <cmath>

namespace prey {
namespace {
constexpr float kFullVolume = 2.5f;  // metres within which nothing gets louder
constexpr size_t kMaxVoices = 40;
constexpr int kAmbienceLoop = 1000;
}  // namespace

Mixer::Mixer(SoundBank bank) : bank_(std::move(bank)) {}

float Mixer::jitter() {
  seed_ = seed_ * 1664525u + 1013904223u;
  return float(seed_ >> 16) / 65536.0f - 0.5f;
}

void Mixer::place(Voice& v, const World& world) {
  if (!v.alive) {
    v.wantLeft = v.wantRight = 0;
    return;
  }
  if (v.own) {
    v.wantLeft = v.wantRight = v.volume * 0.7f;
    v.wantOpen = 1;
  } else {
    Heard h = world.hear(v.sector, v.position);
    float gain = 0;
    if (h.audible) {
      float r = kFullVolume / std::max(h.distance, kFullVolume);
      gain = v.volume * r * (h.clear ? 1.0f : 0.45f);
    }
    // Equal power between the ears; what is behind sounds a little duller.
    float side = std::clamp(dot(h.toward, world.player.right()), -1.0f, 1.0f) * 0.85f;
    float ahead = dot(h.toward, world.player.forward());
    v.wantLeft = gain * std::sqrt((1 - side) / 2);
    v.wantRight = gain * std::sqrt((1 + side) / 2);
    v.wantOpen = (h.clear ? 1.0f : 0.12f) * (ahead < 0 ? 1 + 0.45f * ahead : 1.0f);
  }
  if (v.fresh) {
    if (v.loop < 0) { v.left = v.wantLeft; v.right = v.wantRight; }  // loops fade in instead
    v.open = v.wantOpen;
    v.fresh = false;
  }
}

void Mixer::update(World& world) {
  for (const SoundEvent& e : world.sounds) {
    if (voices_.size() >= kMaxVoices || bank_[size_t(e.sound)].empty()) continue;
    Voice v;
    v.sound = e.sound;
    v.volume = e.volume;
    v.own = e.own;
    v.sector = e.sector;
    v.position = e.position;
    // No two footsteps or shots alike.
    v.speed = 1 + jitter() * (e.sound == Sound::kHeartbeat ? 0.02f : 0.12f);
    voices_.push_back(v);
  }
  world.sounds.clear();

  auto loop = [&](Sound s, int id, float volume, bool own, int sector, V3 position) {
    if (bank_[size_t(s)].empty()) return;
    Voice* found = nullptr;
    for (Voice& v : voices_)
      if (v.loop == id) found = &v;
    if (!found) {
      voices_.emplace_back();
      found = &voices_.back();
      found->sound = s;
      found->loop = id;
      found->speed = 1 + 0.03f * float(id % 5);
    }
    found->alive = true;
    found->volume = volume;
    found->own = own;
    found->sector = sector;
    found->position = position;
  };
  for (Voice& v : voices_)
    if (v.loop >= 0) v.alive = false;
  loop(Sound::kAmbience, kAmbienceLoop, 0.17f, true, 0, {});
  for (size_t i = 0; i < world.rips.size(); ++i) {
    // An opening leaks no sound of its own from the far side: both ends hum.
    const Rip& r = world.rips[i];
    loop(Sound::kRipHum, int(i), 0.35f * std::min(r.half, 1.0f), false, r.sector, r.frame.center);
  }
  for (size_t i = 0; i < world.people.size(); ++i)
    if (world.map.people[i].thing && world.people[i].state != Person::kWaits && world.people[i].state != Person::kGone)
      loop(Sound::kShip, 1000 + int(i), 1.6f, false, world.map.people[i].sector, world.people[i].feet);
  for (Voice& v : voices_) place(v, world);
}

void Mixer::mix(float* out, int frames) {
  std::fill(out, out + frames * 2, 0.0f);
  constexpr float kGlide = 1.0f / (0.02f * kOutputRate);  // gains move over about 20 ms, so nothing clicks
  for (Voice& v : voices_) {
    const Samples& s = bank_[size_t(v.sound)];
    double step = v.speed * kSourceRate / kOutputRate;
    for (int i = 0; i < frames; ++i) {
      size_t k = size_t(v.at);
      if (k >= s.size()) {
        if (v.loop < 0) break;
        v.at = std::fmod(v.at, double(s.size()));
        k = std::min(size_t(v.at), s.size() - 1);
      }
      float next = k + 1 < s.size() ? s[k + 1] : v.loop < 0 ? 0 : s[0];
      float x = s[k] + (next - s[k]) * float(v.at - double(k));
      v.at += step;
      v.left += (v.wantLeft - v.left) * kGlide;
      v.right += (v.wantRight - v.right) * kGlide;
      v.open += (v.wantOpen - v.open) * kGlide;
      v.held += (x - v.held) * v.open;
      out[i * 2] += v.held * v.left;
      out[i * 2 + 1] += v.held * v.right;
    }
  }
  for (int i = 0; i < frames; ++i) {
    duck_ += ((speaking() ? 0.55f : 1.0f) - duck_) * kGlide * 0.2f;
    out[i * 2] *= duck_;
    out[i * 2 + 1] *= duck_;
    if (!speaking()) continue;
    size_t k = size_t(lineAt_);
    float next = k + 1 < line_.size() ? line_[k + 1] : 0, x = (line_[k] + (next - line_[k]) * float(lineAt_ - double(k))) * 0.85f;
    out[i * 2] += x;
    out[i * 2 + 1] += x;
    lineAt_ += double(kSourceRate) / kOutputRate;
  }
  for (int i = 0; i < frames * 2; ++i) out[i] = std::tanh(out[i] * volume);  // squeeze instead of clipping
  std::erase_if(voices_, [&](const Voice& v) {
    return v.loop < 0 ? v.at >= double(bank_[size_t(v.sound)].size()) : !v.alive && v.left + v.right < 1e-3f;
  });
}

}  // namespace prey
