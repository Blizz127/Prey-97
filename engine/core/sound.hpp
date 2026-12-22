// What can be heard. The simulation says what happens and where; engine/audio
// turns that into sound. File names in sounds/ are these names plus ".wav".
#pragma once
#include <array>

#include "math.hpp"

namespace prey {

enum class Sound {
  kShot, kPulse, kSwitch, kReload, kHitWall, kHitFlesh, kCharge, kBolt, kBoltHit,
  kGuardAlert, kGuardPain, kGuardDeath, kHurt, kDeath, kHeartbeat,
  kStep, kJump, kLand, kCross, kMineThrow, kMineLand, kRipOpen, kRipClose, kBreak, kExplosion, kDoor,
  kSwing, kPickup, kHeal, kLocked, kBeastRoar, kBeastBite, kBeastPain, kBeastDeath,
  kRipHum, kAmbience, kShip,  // these three loop
  kCount
};
constexpr int kSoundCount = int(Sound::kCount);
constexpr std::array<const char*, kSoundCount> kSoundNames = {
    "shot", "pulse", "switch", "reload", "hit_wall", "hit_flesh", "charge", "bolt", "bolt_hit",
    "guard_alert", "guard_pain", "guard_death", "hurt", "death", "heartbeat",
    "step", "jump", "land", "cross", "mine_throw", "mine_land", "rip_open", "rip_close", "break", "explosion", "door",
    "swing", "pickup", "heal", "locked", "beast_roar", "beast_bite", "beast_pain", "beast_death",
    "rip_hum", "ambience", "ship"};
constexpr bool loops(Sound s) { return s == Sound::kRipHum || s == Sound::kAmbience; }

// Moments at which somebody may say something. What is said is up to the game's voices.cfg.
enum class Cue { kStart, kSpotted, kKill, kMines, kRip, kBadlyHurt, kDeath, kReturn, kClear, kSpottedBeast, kKillBeast,
                 kStreak, kHeadshot, kUpClose, kBlownUp, kShotSelf, kHeal, kFlat, kLocked, kIdle, kCount };
constexpr std::array<const char*, int(Cue::kCount)> kCueNames = {"start", "spotted", "kill", "mines", "rip", "badly_hurt", "death", "return", "clear", "spotted_beast", "kill_beast",
                                                                "streak", "headshot", "up_close", "blown_up", "shot_self", "heal", "flat", "locked", "idle"};

struct SoundEvent {
  Sound sound{};
  float volume{1};
  bool own{};  // the player's own, heard without direction or distance
  int sector{};
  V3 position;
};

// How a place sounds to the player.
struct Heard {
  bool audible{};
  V3 toward;         // direction it seems to come from, unit length or zero
  float distance{};  // along the way the sound takes, through portals if need be
  bool clear{};      // false: something solid is in between
};

}  // namespace prey
