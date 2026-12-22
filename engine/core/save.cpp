// Saved games: the changing part of a World as bytes, in one fixed order.
#include <cstring>
#include <stdexcept>
#include <type_traits>

#include "world.hpp"

namespace prey {
namespace {

constexpr uint32_t kSaveVersion = 8;

struct Writer {
  std::string out;
  static constexpr bool reading = false;
  void raw(const void* p, size_t n) { out.append(static_cast<const char*>(p), n); }
};
struct Reader {
  const std::string& in;
  size_t at{};
  static constexpr bool reading = true;
  void raw(void* p, size_t n) {
    if (n > in.size() - at) throw std::runtime_error("saved game is cut short");
    std::memcpy(p, in.data() + at, n);
    at += n;
  }
};

template <class A, class T> void item(A& a, T& v) {
  static_assert(std::is_trivially_copyable_v<T>);
  a.raw(&v, sizeof v);
}
template <class A> uint32_t count(A& a, size_t now) {
  uint32_t n = uint32_t(now);
  item(a, n);
  if (n > 1000000) throw std::runtime_error("saved game is damaged");
  return n;
}
template <class A> void item(A& a, std::string& s) {
  uint32_t n = count(a, s.size());
  if constexpr (A::reading) {
    if (n > a.in.size() - a.at) throw std::runtime_error("saved game is cut short");
    s.resize(n);
  }
  if (n) a.raw(s.data(), n);
}
template <class A> void item(A& a, std::vector<bool>& v) {
  uint32_t n = count(a, v.size());
  if constexpr (A::reading) v.resize(n);
  for (uint32_t i = 0; i < n; ++i) {
    uint8_t b = v[i];
    item(a, b);
    v[i] = b != 0;
  }
}
template <class A, class T> void item(A& a, std::vector<T>& v);
template <class A> void item(A& a, Decal& d) {
  item(a, d.kind); item(a, d.sector); item(a, d.center); item(a, d.normal); item(a, d.rim); item(a, d.wall); item(a, d.id);
}
template <class A> void item(A& a, std::pair<float, std::string>& t) { item(a, t.first); item(a, t.second); }
template <class A> void item(A& a, Kit& k) {
  item(a, k.health); item(a, k.battery); item(a, k.weapon); item(a, k.rounds); item(a, k.has); item(a, k.crowbar); item(a, k.carried);
}
template <class A, class T> void item(A& a, std::vector<T>& v) {
  uint32_t n = count(a, v.size());
  if constexpr (A::reading) { v.clear(); v.resize(n); }
  for (T& x : v) item(a, x);
}

// So that a save is not read into another map or a changed one.
uint64_t fingerprint(const Map& m) {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](const void* p, size_t n) {
    for (size_t i = 0; i < n; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull;
  };
  for (size_t n : {m.sectors.size(), m.walls.size(), m.guards.size(), m.doors.size(), m.items.size(), m.switches.size(), m.stations.size(), m.people.size(),
                   m.triggers.size(), m.scripts.size(), m.brushes.size(), sizeof(Player), sizeof(Guard), sizeof(Bolt), sizeof(Chunk), sizeof(Mine)})
    mix(&n, sizeof n);
  for (const DestructibleWall& w : m.walls) mix(w.name.data(), w.name.size());
  for (const Sector& s : m.sectors) mix(&s.box, sizeof s.box);
  return h;
}

}  // namespace

template <class A> void World::everything(A& a) {
  item(a, player); item(a, time); item(a, seed_); item(a, made_); item(a, minesOpened_); item(a, started_); item(a, heart); item(a, portalCrossings);
  item(a, mines); item(a, guards); item(a, people); item(a, gas); item(a, darkAt); item(a, wokeAt); item(a, bashEnds_); item(a, before_); item(a, spared); item(a, shot); item(a, bolts); item(a, decals); item(a, chunks); item(a, doors); item(a, wallHealth);
  item(a, triggerFired); item(a, itemTaken); item(a, switchUsed); item(a, stationCharge); item(a, carried); item(a, timers_); item(a, past_);
  item(a, hitTime); item(a, hurtTime); item(a, diedTime); item(a, shotTime); item(a, lastHitHead); item(a, lastHurtViaPortal);
  item(a, message); item(a, messageAt); item(a, messageFor);
  bool brought = arrived_.has_value();
  item(a, brought);
  if (brought) {
    if (!arrived_) arrived_.emplace();
    item(a, *arrived_);
  } else arrived_.reset();
}

std::string World::save() const {
  Writer w;
  uint32_t version = kSaveVersion;
  uint64_t print = fingerprint(map);
  item(w, version);
  item(w, print);
  const_cast<World*>(this)->everything(w);  // a Writer only reads
  return std::move(w.out);
}

void World::load(const std::string& saved) {
  Reader r{saved};
  uint32_t version{};
  uint64_t print{};
  item(r, version);
  item(r, print);
  if (version != kSaveVersion || print != fingerprint(map)) throw std::runtime_error("saved by another version of the game");
  World fresh(map);
  fresh.everything(r);
  if (r.at != saved.size() || fresh.wallHealth.size() != map.walls.size() || fresh.guards.size() != map.guards.size() || fresh.people.size() != map.people.size() || fresh.gas.size() != map.sectors.size() || fresh.doors.size() != map.doors.size() ||
      fresh.itemTaken.size() != map.items.size() || fresh.switchUsed.size() != map.switches.size() || fresh.stationCharge.size() != map.stations.size() ||
      fresh.triggerFired.size() != map.triggers.size() || size_t(fresh.player.sector) >= map.sectors.size())
    throw std::runtime_error("saved game is damaged");
  fresh.cues.clear();
  fresh.movement = movement;
  fresh.updateRips();
  *this = std::move(fresh);
  events.push_back("loaded");
}

Kit World::kit() const {
  Kit k;
  k.health = player.health;
  k.battery = player.battery;
  k.weapon = player.weapon;
  k.rounds = player.rounds;
  std::copy(std::begin(player.has), std::end(player.has), k.has);
  k.crowbar = player.crowbar;
  k.mines = player.mines;
  k.carried = carried;
  return k;
}

void World::arrive(const Kit& k) {
  player.health = k.health;
  player.battery = k.battery;
  player.weapon = k.weapon;
  player.rounds = k.rounds;
  std::copy(std::begin(k.has), std::end(k.has), player.has);
  player.crowbar = k.crowbar;
  player.mines = k.mines;
  carried = k.carried;
  arrived_ = k;
}

}  // namespace prey
