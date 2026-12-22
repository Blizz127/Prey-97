// Shooting, damage and the Guard. What the 1997 design document says about them,
// and which numbers are ours, is listed in docs/EVIDENCE.md.
#include <algorithm>

#include "world.hpp"

namespace prey {
namespace {
constexpr float kGuardSpeed = 2.0f;
constexpr float kTurnRate = 5.0f;        // radians per second
constexpr float kChest = 1.35f;          // where guards aim and shoot from
constexpr float kSightRange = 30.0f;
constexpr float kSightCone = 0.35f;      // cosine: about 70 degrees to each side
constexpr float kHearRunning = 6.0f;     // walking is silent, as documented
constexpr float kHearShot = 40.0f;       // less than half of that through a wall
constexpr float kAlertTime = 0.4f;
constexpr float kChargeTime = 0.4f;      // the glow before each bolt
constexpr float kBoltSpeed = 11.0f;
constexpr float kPulseSpeed = 28.0f;
constexpr float kPainTime = 0.35f;
constexpr float kDyingTime = 0.8f;
constexpr float kKick = 1.6f;            // the blaster's documented "kinetic punch"

const char* zoneName(Zone z) {
  return z == Zone::kHead ? "head" : z == Zone::kTorso ? "torso" : z == Zone::kArm ? "arm" : "leg";
}
}  // namespace

float World::random() {
  seed_ = seed_ * 1664525u + 1013904223u;
  return float(seed_ >> 16) / 65536.0f;
}

void World::restart() {
  Movement keep = movement;
  *this = World(std::move(map));
  movement = keep;
  events.push_back("restarted");
  cues = {Cue::kReturn};
}

// --- sound ---

void World::emit(Sound s, int sector, V3 position, float volume) {
  if (sounds.size() < 64) sounds.push_back({s, volume, false, sector, position});
}
void World::emitOwn(Sound s, float volume) {
  if (sounds.size() < 64) sounds.push_back({s, volume, true, player.sector, player.eye});
}

bool World::clearLine(int sector, V3 a, V3 b) const {
  for (const Brush& brush : map.brushes)
    if (brush.sector == sector && sweep(brush.solid, {}, a, b - a).t < 1) return false;
  for (size_t i = 0; i < map.walls.size(); ++i)
    if (map.walls[i].sector == sector && wallHealth[i] > 0 && sweep(wallSolids_[i], {}, a, b - a).t < 1) return false;
  return true;
}

// The shortest way from the source to the ear: straight, or through up to
// `portals` openings, in which case the sound comes from the opening.
Heard World::hearFrom(int earSector, V3 ear, int sector, V3 position, int portals) const {
  Heard best;
  auto cost = [](const Heard& h) { return h.distance * (h.clear ? 1.0f : 2.5f); };
  auto consider = [&](const Heard& h) {
    if (!best.audible || cost(h) < cost(best)) best = h;
  };
  if (earSector == sector) {
    V3 d = position - ear;
    consider({true, normalize(d), length(d), clearLine(sector, ear, position)});
  }
  if (portals == 0) return best;
  auto opening = [&](V3 center, const M4& through, int to) {
    V3 d = center - ear;
    Heard beyond = hearFrom(to, point(through, center), sector, position, portals - 1);
    if (!beyond.audible) return;
    V3 toward = normalize(d);
    // Standing in the opening, its middle says nothing about the direction.
    if (length(d) < 1.2f) toward = normalize(toward * (length(d) / 1.2f) + direction(rigidInverse(through), beyond.toward));
    consider({true, toward, length(d) + beyond.distance, beyond.clear && clearLine(earSector, ear, center)});
  };
  for (const Portal& p : map.portals)
    if (p.from == earSector) opening(p.frame.center, p.through, p.to);
  for (const Rip& p : rips)
    if (p.sector == earSector) opening(p.frame.center, p.through, rips[size_t(p.link)].sector);
  return best;
}

Heard World::hear(int sector, V3 position) const { return hearFrom(player.sector, player.eye, sector, position, 2); }

// --- the player's side ---

void World::addImpact(const RayHit& h) {
  if (impacts.size() >= 24) impacts.erase(impacts.begin());
  impacts.push_back({h.sector, h.position, h.normal, time, h.self || h.guard >= 0, false});
}

RayHit World::fire() {
  if (player.sprinting || playerDead()) return {};
  shotTime = time;
  Targets targets;
  targets.guards = targets.player = targets.byPlayer = true;
  RayHit hit = trace(player.sector, player.eye, player.forward(), kEndless, targets);
  V3 along = direction(hit.turned, player.forward());
  addImpact(hit);
  emitOwn(Sound::kShot);
  emit(hit.self || hit.guard >= 0 ? Sound::kHitFlesh : Sound::kHitWall, hit.sector, hit.position + hit.normal * 0.05f, 0.7f);
  soundAlarm(player.sector);
  if (hit.sector != player.sector) soundAlarm(hit.sector);
  if (hit.self) {
    hitTime = time;
    lastHitHead = false;
    events.push_back("shot yourself");
    hurtPlayer(kShotDamage, along * kKick, true);
  } else if (hit.guard >= 0) {
    hitTime = time;
    lastHitHead = hit.zone == Zone::kHead;
    events.push_back(std::string("guard hit: ") + zoneName(hit.zone));
    hurtGuard(hit.guard, kShotDamage * zoneFactor(hit.zone), hit.position - along * 4);
  } else if (hit.wall >= 0) {
    const std::string& name = map.walls[size_t(hit.wall)].name;
    events.push_back((--wallHealth[size_t(hit.wall)] > 0 ? "hit " : "destroyed ") + name);
    if (wallHealth[size_t(hit.wall)] == 0) emit(Sound::kBreak, hit.sector, hit.position);
  }
  return hit;
}

void World::takeWeapon(Player::Weapon w) {
  if (playerDead() || w == player.weapon) return;
  player.weapon = w;
  player.switchedAt = time;
  player.readyAt = time + kSwitchTime;
  emitOwn(Sound::kSwitch, 0.6f);
  if (reloading()) {  // put away empty, so it is loaded now
    player.readyAt = time + kReloadTime;
    emitOwn(Sound::kReload, 0.7f);
  }
}

void World::pullTrigger() {
  if (player.sprinting || playerDead() || time < player.readyAt) return;
  if (player.weapon == Player::kBlaster) {
    if (player.battery < kPulseCost) return;
    player.battery -= kPulseCost;
    player.readyAt = time + kPulseInterval;
    shotTime = time;
    ++player.pulses;
    float side = player.pulses % 2 ? 1.0f : -1.0f;
    bolts.push_back({player.sector, -1, player.eye, player.forward() * kPulseSpeed, time, 0,
                     player.right() * (0.13f + 0.03f * side) - cross(player.right(), player.forward()) * 0.1f});
    emitOwn(Sound::kPulse, 0.8f);
    soundAlarm(player.sector);
    return;
  }
  if (player.rounds == 0) return;
  --player.rounds;
  player.readyAt = time + (player.rounds ? (player.fastFire ? kShotInterval * 0.5f : kShotInterval) : kReloadTime);
  fire();
  if (player.rounds == 0) emitOwn(Sound::kReload, 0.7f);
}

// Talon takes plain damage: the document exempts him from hit locations.
void World::hurtPlayer(float amount, V3 push, bool viaPortal) {
  if (playerDead()) return;
  player.health = std::max(0.0f, player.health - amount);
  player.velocity = player.velocity + push;
  hurtTime = time;
  lastHurtViaPortal = viaPortal;
  if (!playerDead() && player.health < kPlayerHealth * 0.3f && player.health + amount >= kPlayerHealth * 0.3f) cues.push_back(Cue::kBadlyHurt);
  if (playerDead()) {
    cues.push_back(Cue::kDeath);
    diedTime = time;
    events.push_back("you died");
  }
  emitOwn(playerDead() ? Sound::kDeath : Sound::kHurt);
}

void World::hurtGuard(int index, float amount, V3 from) {
  Guard& g = guards[size_t(index)];
  if (!g.alive()) return;
  g.health -= amount;
  g.hurtAt = time;
  if (g.health <= 0) {
    setState(g, Guard::kDying);
    events.push_back("guard killed");
    cues.push_back(std::none_of(guards.begin(), guards.end(), [](const Guard& o) { return o.alive(); }) ? Cue::kClear : Cue::kKill);
    emit(Sound::kGuardDeath, g.sector, g.feet + map.sectors[size_t(g.sector)].up * kChest);
    return;
  }
  if (!g.sees) {
    g.aim = from;  // it at least knows where the shot came from
    g.seenAt = time;
  }
  if (time >= g.painFreeUntil) {
    emit(Sound::kGuardPain, g.sector, g.feet + map.sectors[size_t(g.sector)].up * kChest);
    setState(g, Guard::kPain);
    g.painFreeUntil = time + 1.2f;  // so quick shots cannot hold it still for good
  } else if (g.state == Guard::kStasis) {
    setState(g, Guard::kAttack);
  }
}

// A shot wakes the guards in the room who can hear it. Walls take much of it away.
void World::soundAlarm(int sector) {
  for (Guard& g : guards) {
    if (g.sector != sector || g.state != Guard::kStasis) continue;
    if (player.sector == sector) {
      V3 ear = g.feet + map.sectors[size_t(sector)].up * kChest;
      if (length(player.eye - ear) * (clearLine(sector, player.eye, ear) ? 1.0f : 2.5f) > kHearShot) continue;
    }
    if (player.sector == sector) g.aim = player.eye;
    g.seenAt = time;
    setState(g, Guard::kAlert);
  }
}

// --- the guard's side ---

Box World::guardBody(const Guard& g) const {
  Player p;
  p.frame = standingFrame(map.sectors[size_t(g.sector)].up);
  p.eye = g.feet + p.up() * kEyeHeight;
  return p.body();
}

M4 World::guardPlace(const Guard& g) const {
  M4 turn;
  turn.at(0, 0) = turn.at(1, 1) = std::cos(g.yaw);
  turn.at(1, 0) = std::sin(g.yaw);
  turn.at(0, 1) = -turn.at(1, 0);
  M4 place = standingFrame(map.sectors[size_t(g.sector)].up) * turn;
  for (int i = 0; i < 3; ++i) place.at(i, 3) = g.feet[i];
  return place;
}

void World::setState(Guard& g, Guard::State s) {
  if (g.state == Guard::kStasis && s != Guard::kStasis && s != Guard::kDying) {
    events.push_back("guard alerted");
    cues.push_back(Cue::kSpotted);
    emit(Sound::kGuardAlert, g.sector, g.feet + map.sectors[size_t(g.sector)].up * kChest);
  }
  g.state = s;
  g.since = time;
  g.charge = -1;
  if (s == Guard::kAttack) g.nextShot = std::max(g.nextShot, time + 0.2f + 0.3f * random());
}

// Where the guard would have to aim to hit the player: straight at them, or at
// their image in a portal. The ray itself decides, so portals need no special case.
bool World::findPlayer(const Guard& g, V3& seenAs) const {
  if (playerDead()) return false;
  V3 up = map.sectors[size_t(g.sector)].up, from = g.feet + up * kChest;
  V3 chest = player.eye - player.up() * (kEyeHeight - kChest);
  Targets targets;
  targets.player = true;
  float best = kSightRange;
  auto consider = [&](V3 image) {
    float distance = length(image - from);
    if (distance >= best) return;
    if (!trace(g.sector, from, image - from, distance + 1, targets).self) return;
    best = distance;
    seenAs = image;
  };
  if (g.sector == player.sector) consider(chest);
  for (const Portal& p : map.portals)
    if (p.from == g.sector && p.to == player.sector) consider(point(map.portals[size_t(p.link)].through, chest));
  for (const Rip& p : rips)
    if (p.sector == g.sector && rips[size_t(p.link)].sector == player.sector) consider(point(rips[size_t(p.link)].through, chest));
  return best < kSightRange;
}

bool World::hears(const Guard& g) const {
  V3 up = player.up(), v = player.velocity - up * dot(player.velocity, up);
  return g.sector == player.sector && !playerDead() && player.grounded &&
         length(v) > (movement.walk + movement.run) * 0.5f && length(player.feet() - g.feet) < kHearRunning;
}

// Returns true if something was in the way.
bool World::slideGuard(int index, int axis, float delta) {
  Guard& g = guards[size_t(index)];
  Box body = guardBody(g);
  const Box& room = map.sectors[size_t(g.sector)].box;
  float moved = std::clamp(delta, room.min[axis] - body.min[axis], room.max[axis] - body.max[axis]);
  V3 motion;
  motion[axis] = moved;
  Box shape{body.min - g.feet, body.max - g.feet};
  float t = 1;
  auto test = [&](const auto& s) { t = std::min(t, sweep(s, shape, g.feet, motion).t); };
  for (const Brush& b : map.brushes)
    if (b.sector == g.sector) test(b.solid);
  for (size_t i = 0; i < map.walls.size(); ++i)
    if (map.walls[i].sector == g.sector && wallHealth[i] > 0) test(wallSolids_[i]);
  if (player.sector == g.sector && !playerDead()) test(player.body());
  for (size_t i = 0; i < guards.size(); ++i)
    if (int(i) != index && guards[i].alive() && guards[i].sector == g.sector) test(guardBody(guards[i]));
  g.feet[axis] += moved * t;
  return t < 1 || moved != delta;
}

void World::moveGuard(int index, V3 wish, float dt) {
  Guard& g = guards[size_t(index)];
  V3 up = map.sectors[size_t(g.sector)].up;
  int vertical = std::abs(up.x) > 0.5f ? 0 : std::abs(up.y) > 0.5f ? 1 : 2;
  float sign = up[vertical];
  // Guards mind ledges and keep out of portals in the floor.
  if (g.grounded && length(wish) > 0.01f) {
    RayHit floor = trace(g.sector, g.feet + normalize(wish) * (kPlayerRadius + 0.1f) + up * 0.5f, -up, 1.2f);
    if (floor.portalsCrossed || length(floor.normal) < 0.5f) wish = {};
  }
  float rise = dot(g.velocity, up) - movement.gravity * dt;
  V3 run = g.velocity - up * dot(g.velocity, up);
  run = run + (wish - run) * (1 - std::exp(-10 * dt));
  for (int axis : {(vertical + 1) % 3, (vertical + 2) % 3}) {
    float delta = run[axis] * dt;
    if (std::abs(delta) < 1e-7f) continue;
    Guard before = g;
    if (!slideGuard(index, axis, delta)) continue;
    float got = std::abs(g.feet[axis] - before.feet[axis]);
    if (before.grounded) {  // try again from one stair higher
      Guard flat = g;
      g = before;
      slideGuard(index, vertical, sign * kStepHeight);
      slideGuard(index, axis, delta);
      slideGuard(index, vertical, -sign * kStepHeight);
      if (std::abs(g.feet[axis] - before.feet[axis]) > got + 1e-5f) continue;
      g = flat;
    }
    run[axis] = 0;
  }
  float feet = g.feet[vertical];
  g.grounded = slideGuard(index, vertical, sign * rise * dt) && rise <= 0;
  if (g.grounded) rise = 0;
  else if (rise < 0 && rise > -1 && length(run) > 0.1f) {  // hug stairs and ramps on the way down
    slideGuard(index, vertical, -sign * 0.06f);
    if ((feet - g.feet[vertical]) * sign > 0.06f + std::abs(rise) * dt - 1e-4f) g.feet[vertical] = feet + sign * rise * dt;
  }
  g.velocity = run + up * rise;
  if (g.grounded) {
    int steps = int(g.walked / kStride);
    g.walked += length(run) * dt;
    if (int(g.walked / kStride) != steps) emit(Sound::kStep, g.sector, g.feet + up * 0.1f, 0.8f);
  }
}

void World::updateGuard(int index, float dt) {
  Guard& g = guards[size_t(index)];
  float in = time - g.since;
  if (g.state == Guard::kDead) return;
  if (g.state == Guard::kDying) {
    moveGuard(index, {}, dt);
    if (in > kDyingTime) setState(g, Guard::kDead);
    return;
  }

  V3 up = map.sectors[size_t(g.sector)].up;
  M4 frame = standingFrame(up);
  V3 ahead = direction(frame, forwardFrom(g.yaw, 0));
  auto flat = [&](V3 v) { return v - up * dot(v, up); };
  if (time >= g.nextLook) {
    g.nextLook = time + 0.1f;
    V3 image;
    g.sees = findPlayer(g, image);
    // Unaware guards only notice what is in front of them.
    if (g.sees && g.state == Guard::kStasis && dot(normalize(flat(image - g.feet)), ahead) < kSightCone) g.sees = false;
    if (g.sees) {
      g.aim = image;
      g.seenAt = time;
    } else if (g.state == Guard::kStasis && hears(g)) {
      g.aim = player.eye;
      g.seenAt = time;
      setState(g, Guard::kAlert);
    }
  }

  V3 to = flat(g.aim - g.feet), wish;
  float distance = length(to);
  to = normalize(to);
  if (g.state != Guard::kStasis && distance > 0.1f) {
    float want = std::atan2(dot(to, direction(frame, {0, 1, 0})), dot(to, direction(frame, {1, 0, 0})));
    float turn = std::remainder(want - g.yaw, 6.283185307f);
    g.yaw += std::clamp(turn, -kTurnRate * dt, kTurnRate * dt);
  }

  switch (g.state) {
    case Guard::kStasis:
      if (g.sees) setState(g, Guard::kAlert);
      break;
    case Guard::kAlert:
      if (in > kAlertTime) setState(g, Guard::kAttack);
      break;
    case Guard::kPain:
      if (in > kPainTime) setState(g, Guard::kAttack);
      break;
    case Guard::kSeek:
      if (g.sees) setState(g, Guard::kAttack);
      else if (distance < 0.8f || in > 6) setState(g, Guard::kStasis);
      else wish = to * kGuardSpeed;
      break;
    case Guard::kAttack: {
      if (time - g.seenAt > 0.6f) {
        setState(g, Guard::kSeek);
        break;
      }
      if (g.charge >= 0) {  // stands still to shoot
        g.charge += dt / kChargeTime;
        if (g.charge < 1) break;
        g.charge = -1;
        g.nextShot = time + 0.9f + 0.6f * random();
        V3 from = g.feet + up * kChest;
        emit(Sound::kBolt, g.sector, from);
        bolts.push_back({g.sector, index, from, normalize(g.aim - from) * kBoltSpeed, time, 0});
        break;
      }
      if (g.sees && time >= g.nextShot && dot(ahead, to) > 0.95f) {
        g.charge = 0;
        emit(Sound::kCharge, g.sector, g.feet + up * kChest, 0.7f);
        break;
      }
      // The document has it zig-zag closer while it shoots.
      if (time >= g.nextWeave) {
        g.weave = -g.weave;
        g.nextWeave = time + 0.6f + 0.8f * random();
      }
      float closer = distance > 7 ? 0.8f : distance < 3.5f ? -0.8f : 0;
      wish = normalize(to * closer + cross(up, to) * g.weave) * kGuardSpeed;
      break;
    }
    default: break;
  }
  moveGuard(index, wish, dt);
}

void World::updateBolts(float dt) {
  for (size_t i = 0; i < bolts.size();) {
    Bolt& b = bolts[i];
    Targets targets;
    targets.guards = targets.player = true;
    targets.byGuard = b.portalsCrossed ? -1 : b.owner;
    targets.byPlayer = b.owner < 0 && !b.portalsCrossed;
    RayHit h = trace(b.sector, b.position, b.velocity, length(b.velocity) * dt, targets);
    b.sector = h.sector;
    b.position = h.position;
    b.velocity = direction(h.turned, b.velocity);
    b.drawnOff = direction(h.turned, b.drawnOff);
    b.portalsCrossed += h.portalsCrossed;
    V3 along = normalize(b.velocity);
    bool landed = h.self || h.guard >= 0 || length(h.normal) > 0.5f;
    if (landed) {
      addImpact(h);
      impacts.back().pulse = true;
      emit(Sound::kBoltHit, h.sector, h.position + h.normal * 0.05f, 0.8f);
    }
    if (h.self) {
      events.push_back("hit by a bolt");
      hurtPlayer(b.owner < 0 ? kPulseDamage : kBoltDamage, along * kKick, b.portalsCrossed > 0);
    } else if (h.guard >= 0) {
      if (b.owner < 0) {
        hitTime = time;
        lastHitHead = h.zone == Zone::kHead;
        events.push_back(std::string("guard hit: ") + zoneName(h.zone));
        Guard& g = guards[size_t(h.guard)];
        if (g.alive()) g.velocity = g.velocity + along * kKick;
      }
      hurtGuard(h.guard, (b.owner < 0 ? kPulseDamage : kBoltDamage) * zoneFactor(h.zone), h.position - along * 4);
    } else if (h.wall >= 0 && b.owner < 0) {
      const std::string& name = map.walls[size_t(h.wall)].name;
      events.push_back((--wallHealth[size_t(h.wall)] > 0 ? "hit " : "destroyed ") + name);
      if (wallHealth[size_t(h.wall)] == 0) emit(Sound::kBreak, h.sector, h.position);
    }
    if (landed || time - b.born > 6) bolts.erase(bolts.begin() + long(i));
    else ++i;
  }
  std::erase_if(impacts, [&](const Impact& p) { return time - p.at > 0.25f; });
}

}  // namespace prey
