#include <sstream>

#include "../engine/audio/mixer.hpp"
#include "../engine/audio/voices.hpp"
#include "check.hpp"
using namespace prey;

static Map parse(const std::string& body) {
  std::istringstream in("version 1\n" + body);
  return parseMap(in, "test");
}
static double level(const std::vector<float>& s, int channel) {
  double sum = 0;
  for (size_t i = size_t(channel); i < s.size(); i += 2) sum += double(s[i]) * s[i];
  return std::sqrt(sum / double(s.size() / 2));
}
// A bank where only one sound exists: a steady buzz with plenty of treble.
static SoundBank only(Sound s, float seconds = 1) {
  SoundBank bank;
  bank[size_t(s)].resize(size_t(seconds * kSourceRate));
  for (size_t i = 0; i < bank[size_t(s)].size(); ++i) bank[size_t(s)][i] = i % 6 < 3 ? 0.5f : -0.5f;
  return bank;
}
struct Levels { double left, right; };
static Levels play(World& w, V3 at, int sector, float yaw = 0) {
  Mixer m(only(Sound::kBolt));
  w.player.yaw = yaw;
  w.sounds = {{Sound::kBolt, 1, false, sector, at}};
  m.update(w);
  std::vector<float> out(4096 * 2);
  m.mix(out.data(), 4096);
  return {level(out, 0), level(out, 1)};
}

int main() {
  // Every built-in sound is audible, within range and starts without delay.
  for (int i = 0; i < kSoundCount; ++i) {
    Samples s = synthesize(Sound(i));
    float peak = 0, early = 0;
    bool sane = true;
    for (size_t k = 0; k < s.size(); ++k) {
      sane = sane && std::isfinite(s[k]) && std::abs(s[k]) <= 0.901f;
      peak = std::max(peak, std::abs(s[k]));
      if (k < size_t(0.15f * kSourceRate)) early = std::max(early, std::abs(s[k]));
    }
    CHECK(sane && peak > 0.85f && early > 0.05f);
    if (loops(Sound(i))) CHECK(std::abs(s.front() - s.back()) < 0.12f);  // no click at the seam
  }

  // Sides, distance, walls.
  const std::string room = "sector a green 0 0 0 40 20 5\nspawn a 20 10 1.7\n";
  World w(parse(room));
  Levels left = play(w, {20, 14, 1.7f}, 0), right = play(w, {20, 6, 1.7f}, 0), front = play(w, {24, 10, 1.7f}, 0);
  CHECK(left.left > 3 * left.right && right.right > 3 * right.left);
  CHECK_NEAR(front.left, front.right, 1e-3);
  Levels turned = play(w, {20, 14, 1.7f}, 0, 3.1415927f);
  CHECK(turned.right > 3 * turned.left);  // facing the other way swaps the ears
  Levels far = play(w, {36, 10, 1.7f}, 0);
  CHECK(front.left > 3 * far.left && far.left > 0.001);
  World walled(parse(room + "brush a 1 0 0 22.5 auto -1 0 0 -22 auto 0 1 0 20 auto 0 -1 0 0 auto 0 0 1 5 auto 0 0 -1 0 auto\n"));
  CHECK(play(walled, {24, 10, 1.7f}, 0).left < 0.4 * front.left);

  // Through a portal: from where the opening is, over the length of the way.
  World p(parse("sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 30 10 4\nspawn a 5 5 1.7\n"
                "portal p a b 5 10 1 -1 0 0 0 0 1 0 2\nportal q b a 20 5 1 0 -1 0 0 0 1 0 2\n"));
  Heard h = p.hear(1, {22, 5, 1.7f});
  CHECK(h.audible && h.clear && h.toward.y > 0.95f);
  CHECK_NEAR(h.distance, 5.05 + 2.12, 0.05);
  Levels door = play(p, {22, 5, 1.7f}, 1);
  CHECK(door.left > 2 * door.right);
  World apart(parse("sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 30 10 4\nspawn a 5 5 1.7\n"));
  CHECK(!apart.hear(1, {22, 5, 1.7f}).audible && play(apart, {22, 5, 1.7f}, 1).left == 0);

  // One-shots end; loops go on, follow their rip and fade when it is gone.
  Mixer once(only(Sound::kBolt, 0.2f));
  w.sounds = {{Sound::kBolt, 1, true, 0, {}}};
  once.update(w);
  std::vector<float> out(kOutputRate * 2);
  CHECK(once.playing() == 1);
  once.mix(out.data(), kOutputRate / 2);
  CHECK(once.playing() == 0 && w.sounds.empty());
  World r(parse(room + "rip p q a 23 10 0 0 2\nrip q p a 36 10 0 0 2\n"));
  Mixer hum(only(Sound::kRipHum));
  for (int i = 0; i < 5; ++i) { hum.update(r); hum.mix(out.data(), kOutputRate); }
  CHECK(hum.playing() == 2 && level(out, 0) > 0.01);
  r.rips.clear();
  for (int i = 0; i < 3; ++i) { hum.update(r); hum.mix(out.data(), kOutputRate); }
  CHECK(hum.playing() == 0 && level(out, 0) < 1e-3);

  // The loudest pile-up stays in range.
  Mixer loud(only(Sound::kShot));
  for (int i = 0; i < 64; ++i) w.sounds.push_back({Sound::kShot, 1, true, 0, {}});
  loud.update(w);
  loud.mix(out.data(), 4096);
  bool inRange = true;
  for (int i = 0; i < 8192; ++i) inRange = inRange && std::abs(out[size_t(i)]) <= 1;
  CHECK(inRange && loud.playing() == 40);

  // What the simulation reports: gaits, the heart, a guard's steps.
  auto count = [](World& g, float seconds, Input in, Sound s, bool own) {
    int n = 0;
    for (int i = 0; i < int(seconds * 60); ++i) {
      g.step(1 / 60.f, in);
      for (const SoundEvent& e : g.sounds) n += e.sound == s && e.own == own;
      g.sounds.clear();
    }
    return n;
  };
  World g(parse(room));
  CHECK(count(g, 4, {1, 0, false, true, false}, Sound::kStep, true) == 0);  // walking is silent
  int ran = count(g, 4, {-1, 0, false, false, false}, Sound::kStep, true);
  CHECK(ran >= 8 && ran <= 11);
  int calm = count(g, 10, {}, Sound::kHeartbeat, true);
  g.player.health = 15;
  int hurt = count(g, 10, {}, Sound::kHeartbeat, true);
  CHECK(calm >= 10 && calm <= 12 && hurt > 2 * calm);
  World enemy(parse(room + "guard a 32 10 0 180\n"));
  CHECK(count(enemy, 5, {}, Sound::kStep, false) > 3);
  CHECK(count(enemy, 5, {}, Sound::kBolt, false) > 0);
  {  // Voices: which line, and when to be quiet.
    std::istringstream cfg("# x\nstart a.wav\nset two\nkill b.wav # y\nkill c.wav\nsound break boom.wav\n");
    VoiceScript script = parseVoices(cfg, "t");
    CHECK(script.lines.size() == 3 && script.sounds.at("break") == "boom.wav" && script.lines[2].cue == Cue::kKill && script.lines[0].set.empty() && script.lines[2].set == "two");
    for (const char* bad : {"nothing a.wav\n", "kill\n", "kill ../a.wav\n", "sound moo a.wav\n"}) {
      bool threw = false;
      std::istringstream in(bad);
      try { parseVoices(in, "t"); } catch (const std::runtime_error&) { threw = true; }
      CHECK(threw);
    }
    Narrator n({Cue::kStart, Cue::kKill, Cue::kKill});
    CHECK(n.next({Cue::kStart}, 0.1f, false) == -1);  // a breath first
    CHECK(n.next({}, 0.5f, false) == 0);
    CHECK(n.next({Cue::kKill}, 1, true) == -1);       // not over another line
    int said = 0, previous = -1;
    bool repeated = false;
    for (int i = 0; i < 600; ++i) {  // a kill every second for ten minutes
      int line = n.next({Cue::kKill}, 1, false);
      if (line < 0) continue;
      ++said;
      repeated |= line == previous;
      previous = line;
    }
    CHECK(said > 20 && said < 70 && !repeated);
    CHECK(Narrator{}.next({Cue::kStart}, 1, false) == -1);
    // Rare moments are always worth a word if nobody is talking; without one of their own, a
    // special kill is still a kill. The story hushes whatever was about to be said.
    Narrator r({Cue::kKill, Cue::kShotSelf});
    CHECK(r.next({Cue::kShotSelf}, .5f, false) == -1 && r.next({}, .5f, false) == 1);
    for (int i = 0; i < 10; ++i) r.next({}, 1, false);
    CHECK(r.next({Cue::kStreak}, .1f, false) == -1 && r.next({}, .5f, false) == 0);
    for (int i = 0; i < 10; ++i) r.next({}, 1, false);
    r.next({Cue::kShotSelf}, .1f, false);
    r.hush();
    CHECK(r.next({}, .5f, false) == -1);
    // Slower, at the same pitch.
    Samples tone(22050);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = .5f * std::sin(float(i) * 6.2831853f * 150 / 22050);
    Samples slow = slower(tone, 1.25f);
    int waves = 0;
    float peak = 0;
    for (size_t i = 1; i < slow.size(); ++i) { waves += slow[i - 1] < 0 && slow[i] >= 0; peak = std::max(peak, std::abs(slow[i])); }
    CHECK(std::abs(int(slow.size()) - 27562) < 3 && std::abs(waves - 187) < 6 && peak > .45f && peak < .56f);
    CHECK(slower(tone, 1).size() == tone.size() && slower(Samples(100, .1f), 2).size() == 100);
    CHECK(unhurried("Ten words that somebody has said in much too short a time.", "talon", 2) > 1.2f && unhurried("Slowly.", "talon", 3) == 1);
    std::istringstream captions("# of 1998\nTBx01 Two words.\r\n\nTBy01\n");
    auto words = parseCaptions(captions);
    CHECK(words.size() == 1 && words.at("TBx01") == "Two words.");

    Mixer m(SoundBank{});
    std::vector<float> out(2000);
    m.speak(Samples(500, 0.5f));
    m.mix(out.data(), 400);
    CHECK(m.speaking() && out[100] > 0.3f && out[101] == out[100]);
    m.mix(out.data(), 1000);
    CHECK(!m.speaking() && out[1999] == 0);
  }
  return finish("audio");
}
