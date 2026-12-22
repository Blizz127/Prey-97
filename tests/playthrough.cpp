// Plays the campaign from start to end with a stand-in for a person: it notices enemies late, turns
// at a human speed and aims badly. It cannot say whether a level is fun, only whether its fights
// can be won, how close they are and where they kill. Prints a table over many games.
//   prey_playthrough [games] [skill: poor|average|good]
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <string>

#include "../engine/core/world.hpp"

using namespace prey;

namespace {

struct Skill {
  float reaction, turn, wobble;  // seconds, radians per second, radians of error
};
const Skill kPoor{0.6f, 2.6f, 0.09f}, kAverage{0.4f, 4.0f, 0.055f}, kGood{0.25f, 6.5f, 0.03f};

struct Over {};  // died, or cannot go on

struct Player98 : World {
  Skill skill;
  std::mt19937 random;
  V3 last;               // the waypoint before this one, to get back on the way after a fight
  float sawAt{-1}, wobbleAt{-1}, yawOff{}, pitchOff{}, side{1}, sideAt{}, lowest{kPlayerHealth}, hurt{};
  bool still{};          // no dodging: there is a drop
  std::string trouble;
  int room{};            // where it wants to be

  Player98(const std::string& name, Skill s, unsigned seed) : World(loadMap(std::string(PREY_MAP_DIR) + "/" + name + ".p98map")), skill(s), random(seed) {
    last = player.eye;
    room = player.sector;
  }

  int wallNamed(const std::string& name) const {
    for (size_t i = 0; i < map.walls.size(); ++i)
      if (map.walls[i].name == name) return int(i);
    throw std::runtime_error("no breakable " + name);
  }
  // How far the doorways so far have turned the player: the yaw is relative to that.
  float turned() const { V3 x = direction(player.frame, {1, 0, 0}); return std::atan2(x.y, x.x); }
  float normal() { return std::normal_distribution<float>()(random); }

  int enemy() {
    int best = -1;
    float nearest = 30;
    for (size_t i = 0; i < guards.size(); ++i) {
      const Guard& g = guards[i];
      if (!g.alive() || g.sector != player.sector) continue;
      V3 to = g.feet + player.up() * (g.beast ? 0.6f : 1.2f) - player.eye;
      float d = length(to);
      if (d > nearest) continue;
      // Behind its back it notices only what is close enough to hear, or has just bitten.
      if (dot(normalize(to), player.heading()) < 0.6f && d > 4 && time - hurtTime > 1.5f) continue;
      Targets t;
      t.guards = t.byPlayer = true;
      if (trace(player.sector, player.eye, normalize(to), d + 1, t).guard != int(i)) continue;
      best = int(i);
      nearest = d;
    }
    return best;
  }

  // One step of the game. True if it was spent fighting.
  bool tick(Input walk) {
    if (playerDead()) {
      trouble = "died";
      throw Over{};
    }
    float before = player.health;
    int foe = enemy();
    if (foe < 0) sawAt = -1;
    else if (sawAt < 0) sawAt = time;
    bool fighting = foe >= 0 && time - sawAt > skill.reaction;
    if (fighting) {
      walk = {};
      const Guard& g = guards[size_t(foe)];
      if (time - wobbleAt > 0.35f) {
        wobbleAt = time;
        const float settled = skill.wobble * std::clamp(5 / length(g.feet - player.eye), 0.3f, 1.0f);
        yawOff = normal() * settled;
        pitchOff = normal() * settled * 0.7f;
      }
      V3 to = g.feet + player.up() * (g.beast ? 0.6f : 1.2f) - player.eye;
      float d = length(to), flat = std::sqrt(to.x * to.x + to.y * to.y);
      auto turn = [&](float& now, float want) {
        float off = std::remainder(want - now, 6.283185307f);
        now += std::clamp(off, -skill.turn / 60, skill.turn / 60);
        return std::abs(off);
      };
      float off = turn(player.yaw, std::atan2(to.y, to.x) - turned() + yawOff) + turn(player.pitch, std::atan2(to.z, flat) + pitchOff);
      bool hands = player.weapon == Player::kWrench;
      if (player.has[Player::kRevolver] && hands) takeWeapon(Player::kRevolver);
      if (player.has[Player::kBlaster] && player.weapon != Player::kBlaster && player.battery > 0.5f) takeWeapon(Player::kBlaster);
      if (player.weapon == Player::kBlaster && player.battery < 0.05f) takeWeapon(Player::kRevolver);
      if (off < 0.12f && (!hands || d < kSwingReach)) pullTrigger();
      if (time - sideAt > 0.9f) {
        sideAt = time;
        side = -side;
      }
      if (hands) walk.forward = d > 1.4f ? 1.0f : 0.0f;
      else if (!still) {
        walk.forward = g.beast && d < 4 ? -1.0f : 0.0f;
        walk.strafe = side;
      }
    }
    step(1 / 60.f, walk);
    if (inScene()) skipScene();
    hurt += std::max(0.0f, before - player.health);
    lowest = std::min(lowest, player.health);
    return fighting;
  }

  void wait(float seconds) {
    for (float end = time + seconds; time < end && leaveFor.empty();) tick({});
  }

  bool walkTo(V3 goal, float limit, bool level = true) {
    float left = limit;
    while (left > 0 && leaveFor.empty()) {
      V3 d{goal.x - player.eye.x, goal.y - player.eye.y, 0};
      if (length(d) < 0.15f) return true;
      if (sawAt < 0 || time - sawAt <= skill.reaction) {
        player.yaw = std::atan2(d.y, d.x) - turned();
        if (level) player.pitch = 0;
      }
      if (tick({1, 0, false})) return false;
      left -= 1 / 60.f;
    }
    if (leaveFor.empty()) {
      trouble = "stuck";
      throw Over{};
    }
    return true;
  }

  // Backed out of the room in a fight: through the doorway again.
  void comeBack() {
    for (float end = time + 20; player.sector != room && time < end;) {
      const Portal* way = nullptr;
      for (const Portal& p : map.portals)
        if (p.from == player.sector && p.to == room) way = &p;
      if (!way) return;
      V3 d = way->frame.center - player.eye;
      for (int i = 0; i < 2; ++i)
        if (i == way->axis) d[i] += way->maxSide ? 0.6f : -0.6f;
      if (sawAt < 0) player.yaw = std::atan2(d.y, d.x) - turned();
      tick({1, 0, false});
    }
  }

  void to(float x, float y) {
    const V3 goal{x, y, 0};
    int tries = 0;
    for (;;) {
      comeBack();
      if (walkTo(goal, 40)) break;
      while (enemy() >= 0) tick({});
      // Knocked off the way: back to where it was clear. If that does not work, straight on.
      if (++tries < 60) {
        V3 d{last.x - player.eye.x, last.y - player.eye.y, 0};
        if (length(d) < 6) {
          float end = time + 3;
          while (time < end && enemy() < 0 && length(V3{last.x - player.eye.x, last.y - player.eye.y, 0}) > 0.2f) {
            player.yaw = std::atan2(last.y - player.eye.y, last.x - player.eye.x) - turned();
            tick({1, 0, false});
          }
        }
      }
    }
    last = goal;
    room = player.sector;
  }

  void face(float degrees, float pitch = 0) {
    while (enemy() >= 0) tick({});
    player.yaw = degrees * 0.0174533f - turned();
    player.pitch = pitch;
  }
  void press(float degrees, float pitch = 0) {
    face(degrees, pitch);
    use();
    wait(0.8f);
  }
  void into(const char* room, float degrees) {
    for (float end = time + 25; map.sectors[size_t(player.sector)].name != room;) {
      if (time > end) {
        trouble = std::string("stuck before ") + room;
        throw Over{};
      }
      face(degrees);
      for (const Portal& door : map.portals)
        if (door.from == player.sector && map.sectors[size_t(door.to)].name == room) {
          V3 d = door.frame.center - player.eye;
          d[door.axis] += door.maxSide ? 0.6f : -0.6f;
          if (sawAt < 0) player.yaw = std::atan2(d.y, d.x) - turned();
        }
      tick({1, 0, false});
    }
    last = player.eye;
    this->room = player.sector;
  }
  // At a health station, if there is a reason.
  void heal(float x, float y, float degrees) {
    if (player.health > 70) return;
    V3 back = last;
    to(x, y);
    face(degrees);
    for (float end = time + 4; time < end;) {
      keepUsing(1 / 60.f);
      tick({});
    }
    to(back.x, back.y);
  }
  void clear(float seconds) {  // stay until it has been quiet
    for (float quiet = 0; quiet < seconds; quiet += 1 / 60.f)
      if (tick({})) quiet = 0;
  }
};

void house(Player98& p) {
  p.wait(4);
  p.to(18.67f, 19.2f); p.press(90); p.to(18.67f, 20.85f); p.to(19.47f, 20.75f); p.press(90); p.to(19.47f, 23.3f); p.to(17.7f, 23.7f);
  p.to(19.47f, 23.3f); p.to(19.47f, 20.85f); p.to(18.67f, 20.75f); p.to(18.67f, 19.2f); p.to(18.9f, 16); p.to(18.07f, 13); p.press(-90);
  p.to(18.07f, 9); p.clear(4);
  p.to(31, 9.5f); p.to(38.5f, 11.07f); p.heal(40.9f, 12.6f, 150); p.to(42, 11.07f); p.to(43.3f, 12.65f); p.to(43.8f, 14.6f);
  p.to(43.3f, 12.65f); p.still = true; p.to(48.9f, 12.75f); p.clear(1); p.to(43.0f, 12.65f); p.still = false; p.clear(2);
  p.to(42, 11.07f); p.heal(40.9f, 12.6f, 150); p.to(43.0f, 12.65f); p.to(43.0f, 14.2f); p.to(52.5f, 16.2f); p.clear(1); p.to(52.5f, 16.2f); p.press(90, -0.2f); p.wait(6);
}

void station(Player98& p) {
  p.to(27, 24.5f); p.clear(4);
  p.to(28.5f, 34.0f); p.to(30, 32.5f); p.to(43.5f, 32.5f); p.to(43.5f, 37.0f); p.to(39.6f, 38.6f); p.heal(38.8f, 38.6f, 180); p.to(39.2f, 41.87f); p.press(180);
  p.to(36.7f, 41.8f); p.to(36.4f, 40.0f); p.to(30, 39.9f); p.to(28.7f, 41.8f); p.to(26.8f, 41.7f); p.to(26.8f, 39.4f); p.clear(5);
  p.to(26.8f, 41.7f); p.to(28.6f, 41.8f); p.to(28.6f, 34); p.to(43.5f, 32.5f); p.to(43.5f, 37.0f); p.heal(38.8f, 38.6f, 180); p.to(43.5f, 37.0f); p.to(43.5f, 32.5f); p.to(50.5f, 32.8f); p.to(55, 32.5f); p.clear(5);
  p.to(55.5f, 25.5f); p.to(65.6f, 25.8f); p.to(65.6f, 28.9f); p.press(90, -0.2f); p.wait(4);
}

void base(Player98& p) {
  p.to(22, 11.8f); p.heal(22.25f, 14.1f, 90); p.to(27, 16); p.to(27, 22); p.clear(4);
  p.to(28, 30); p.into("stairs", 90); p.to(101.5f, 12.5f); p.into("control", 90);
  p.to(203, 5.5f); p.heal(200.7f, 5.5f, 180); p.to(203, 9.0f); p.to(205.2f, 9.6f); p.press(90, -0.3f); p.clear(3); p.to(203, 5.5f); p.heal(200.7f, 5.5f, 180);
  p.to(203, 9.4f); p.into("silo", 90); p.still = true;
  p.to(313.5f, 1.2f); p.to(316.0f, 2.8f); p.to(318.8f, 4.0f); p.to(318.8f, 15.5f); p.to(317.0f, 16.6f); p.to(314.4f, 18.2f);
  p.to(304.4f, 18.4f); p.to(302.8f, 16.8f); p.to(301.4f, 15.2f); p.to(301.3f, 10.0f); p.to(301.3f, 5.4f); p.to(303.2f, 5.2f); p.clear(1); p.still = false;
  p.to(304.5f, 10); p.to(307.5f, 15.5f); p.heal(311.5f, 19.2f, 90); p.into("tunnel", 90);
  p.to(402, 14.5f); p.takeWeapon(Player::kRevolver); p.wait(1);
  for (int i = 0; i < 6; ++i) { p.face(94.1f, -0.149f); p.pullTrigger(); p.wait(0.7f); }
  p.to(402, 22.0f); p.into("old_alien", 90); p.clear(2);
  p.to(505.5f, 6.2f); p.to(508.2f, 8.4f); p.to(509.2f, 8.9f); p.clear(5);
  p.to(509.0f, 7.4f); p.to(512.5f, 8); p.to(517.2f, 9); p.into("new_alien", 0); p.to(605.5f, 4); p.heal(606.9f, 7.2f, 90); p.to(609, 4); p.clear(4);
  p.heal(606.9f, 7.2f, 90); p.to(626, 4); p.into("way_out", 0); p.to(709.5f, 2.5f);
}

void canyon(Player98& p) {
  p.heal(23.9f, 4, 0); p.to(23.2f, 15); p.clear(4); p.to(24.0f, 21); p.to(23, 31.5f); p.clear(2); p.to(23, 36); p.clear(3); p.to(23, 40.5f); p.to(23, 43);
}

void shuttle(Player98& p) {
  p.heal(0.9f, 1.8f, 180); p.to(2.2f, 2.2f); p.clear(1); p.to(6.0f, 3.0f); p.clear(4);
  p.to(5.6f, 7.4f); p.to(4.4f, 11.9f); p.to(1.2f, 12); p.press(180, -0.1f); p.clear(1); p.to(4.4f, 11.9f); p.to(14.8f, 12.0f); p.into("hall", 90);
  p.clear(3); p.to(110, 2); p.clear(2);
  // The conduits are a detour, to heal and for the weapon. A player who feels well leaves them out.
  if (p.player.health < 70 || !p.player.has[Player::kBlaster]) {
    p.to(113, 2.4f); p.face(90, -0.3f);
    for (int i = 0; i < 6; ++i) { p.pullTrigger(); p.wait(0.7f); p.face(90, -0.3f); }
    p.into("conduit", 90); p.to(201.2f, 17); p.into("electric", 90); p.clear(1); p.to(302, 6.2f); p.to(301.4f, 6.2f); p.heal(308.2f, 6.2f, 0); p.to(302, 5); p.to(302, 1.2f); p.into("conduit", -90); p.to(201.2f, 3);
    p.into("hall", -90);
  }
  p.to(118, 2); p.clear(2); p.to(125.05f, 1.3f); p.press(-90, -0.2f); p.to(125.0f, 2); p.into("lock", 0);
  p.to(404.8f, 3.4f); p.wait(1.5f); p.takeWeapon(Player::kRevolver); p.wait(.5f);
  for (int i = 0; i < 8 && p.wallHealth[size_t(p.wallNamed("port0"))] > 0; ++i) { p.face(98, 0); p.pullTrigger(); p.wait(0.6f); }
  p.wait(3);
  p.to(406.2f, 4.4f);
  for (int i = 0; i < 8 && p.wallHealth[size_t(p.wallNamed("override"))] > 0; ++i) { p.face(28.5f, -0.06f); p.pullTrigger(); p.wait(0.6f); }
  p.wait(1); p.to(405.8f, 2.7f); p.into("cells", 0); p.clear(3);
  p.to(519.5f, 4.5f); p.clear(1); p.to(523.5f, 4.5f);
  for (int i = 0; i < 8 && p.wallHealth[size_t(p.wallNamed("controls"))] > 0; ++i) { p.face(0, -0.08f); p.pullTrigger(); p.wait(0.6f); }
  p.to(520.2f, 4.2f); p.to(520.2f, 2.0f); p.to(521.9f, 1.9f);
  for (int i = 0; i < 12 && p.wallHealth[size_t(p.wallNamed("hidden_panel"))] > 0; ++i) { p.face(-90, -0.2f); p.pullTrigger(); p.wait(0.6f); }
  p.to(522.2f, 1.4f); p.into("back", -90); p.to(602.5f, 11); p.to(602.5f, 2.4f); p.heal(604.2f, 2.4f, 0); p.to(602.0f, 1.6f); p.into("upper", 180);
  p.to(703.5f, 3.5f); p.clear(4); p.heal(706.9f, 0.9f, -90); p.to(710.4f, 3.4f); p.to(713, 3.6f); p.clear(4); p.to(722, 3.4f); p.clear(2);
  p.to(729.5f, 3.5f); p.into("bridge", 0); p.to(804, 7);
  p.to(802.8f, 9.5f); p.to(801.0f, 9.5f); p.press(180, -0.1f); p.to(810, 9.6f); p.wait(9);
  while (p.dark() < 1) p.tick({});
}

struct Tally {
  int played{}, died{}, stuck{};
  float hurt{}, lowest{}, seconds{};
  std::map<std::string, int> where;
};

}  // namespace

int main(int argc, char** argv) {
  const int games = argc > 1 ? std::atoi(argv[1]) : 40;
  const std::string name = argc > 2 ? argv[2] : "average";
  const Skill skill = name == "poor" ? kPoor : name == "good" ? kGood : kAverage;
  struct Level { const char* name; void (*play)(Player98&); Tally tally; };
  Level levels[] = {{"talon_house", house, {}}, {"gas_station", station, {}}, {"missile_base", base, {}}, {"canyon", canyon, {}}, {"trocaran_shuttle", shuttle, {}}};
  for (int game = 0; game < games; ++game) {
    std::optional<Kit> kit;
    for (Level& l : levels) {
      Player98 p(l.name, skill, unsigned(game) * 7 + 1);
      if (kit) p.arrive(*kit);
      p.lowest = p.player.health;
      Tally& t = l.tally;
      ++t.played;
      try {
        l.play(p);
      } catch (Over) {
        (p.trouble == "died" ? t.died : t.stuck)++;
        const Sector& s = p.map.sectors[size_t(p.player.sector)];
        ++t.where[p.trouble + " in " + s.name + " " + std::to_string(int(p.player.eye.x) / 4 * 4) + " " + std::to_string(int(p.player.eye.y) / 4 * 4)];
        p.player.health = 60;  // goes on, as after loading
      }
      t.hurt += p.hurt;
      t.lowest += p.lowest;
      t.seconds += p.time;
      kit = p.kit();
      if (l.play == house) kit->has[Player::kRevolver] = true;
      if (l.play == base) kit->has[Player::kBlaster] = true;
    }
  }
  bool bad = false;
  std::cout << games << " games, " << name << " player\n";
  for (Level& l : levels) {
    const Tally& t = l.tally;
    std::cout << "  " << l.name << ": died " << t.died << ", stuck " << t.stuck << ", lost " << int(t.hurt / float(t.played)) << " health, lowest "
              << int(t.lowest / float(t.played)) << ", " << int(t.seconds / float(t.played)) << " s\n";
    for (auto& [w, n] : t.where) std::cout << "      " << n << " x " << w << "\n";
    bad = bad || t.stuck * 5 > games || t.died * 4 > games;
  }
  // For the test: the end can be reached, and an average player usually survives.
  return bad;
}
