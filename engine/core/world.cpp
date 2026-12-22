#include "world.hpp"

#include <algorithm>
#include <utility>

namespace prey {
namespace {
constexpr float kResponse = 12.0f;  // how fast velocity approaches the wish, 1/s
constexpr float kMaxFall = 22.0f;  // endless falls need a limit
constexpr float kMaxStep = 1.0f / 120.0f;
constexpr float kSlack = 1e-3f;
constexpr int kMaxRayPortals = 16;
constexpr float kMineSpeed = 9.0f;
constexpr float kMineSize = 0.05f;
constexpr float kMineHalf = 1.0f;       // half the size of the opening a mine makes
constexpr float kMineOpening = 0.35f;   // seconds until it is fully open
}  // namespace

Box Player::body() const {
  V3 u = up(), feetEnd = eye - u * kEyeHeight, headEnd = eye + u * (kPlayerHeight - kEyeHeight);
  Box b;
  for (int i = 0; i < 3; ++i) {
    float side = std::abs(u[i]) > 0.5f ? 0 : kPlayerRadius;
    b.min[i] = std::min(feetEnd[i], headEnd[i]) - side;
    b.max[i] = std::max(feetEnd[i], headEnd[i]) + side;
  }
  return b;
}

World::World(Map m) : map(std::move(m)) {
  player.sector = map.spawnSector;
  player.eye = map.spawnEye;
  player.eye.z = std::max(player.eye.z, map.sectors[player.sector].box.min.z + kEyeHeight);
  player.yaw = map.spawnYaw;
  player.pitch = map.spawnPitch;
  for (const DestructibleWall& w : map.walls) {
    wallHealth.push_back(w.health);
    wallSolids_.push_back(makeSolid(w.box));
  }
  doors.resize(map.doors.size());
  for (size_t i = 0; i < doors.size(); ++i) doors[i].locked = map.doors[i].locked;
  itemTaken.assign(map.items.size(), false);
  switchUsed.assign(map.switches.size(), false);
  stationCharge.assign(map.stations.size(), kStationCharge);
  if (map.unarmed) {
    player.has[Player::kRevolver] = player.has[Player::kBlaster] = false;
    player.has[Player::kWrench] = !map.emptyHanded;
    player.weapon = map.emptyHanded ? Player::kNothing : Player::kWrench;
    player.mines = false;
  }
  for (size_t i = 0; i < doors.size(); ++i)
    for (bool open : {false, true}) doorSolids_.push_back(makeSolid(doorBox(int(i), open)));
  triggerFired.assign(map.triggers.size(), false);
  for (const GuardSpawn& p : map.guards) {
    Guard g;
    g.sector = p.sector;
    g.feet = p.feet;
    g.yaw = p.yaw;
    g.beast = p.beast;
    if (p.beast) g.health = kBeastHealth;
    g.group = p.group;
    g.present = p.group < 0 || !map.groups[size_t(p.group)].waits;
    guards.push_back(g);
  }
  gas.resize(map.sectors.size());
  for (const PersonSpawn& p : map.people) {
    Person who;
    who.feet = who.goal = p.feet;
    who.yaw = p.yaw;
    if (p.waits) who.state = Person::kWaits;
    people.push_back(who);
  }
  if (!map.exact95 && !tellsStory()) cues.push_back(Cue::kStart);
  updateRips();
}

void World::updateRips() {
  rips.clear();
  for (const RipSpawn& p : map.rips) {
    V3 up = map.sectors[p.sector].up, foot = p.foot;
    if (p.period > 0) foot = foot + p.slide * (0.5f - 0.5f * std::cos(time / p.period * 6.283185307f));
    V3 normal = direction(standingFrame(up), forwardFrom(p.yaw + p.spin * time, 0));
    rips.push_back({p.sector, p.link, uprightFrame(foot, up, normal, p.half), p.half, {}, p.rings});
  }
  if (minesOpen()) {
    float grown = std::clamp((time - minesOpened_) / kMineOpening, 0.02f, 1.0f);
    float half = kMineHalf * (1 - (1 - grown) * (1 - grown));
    int first = int(rips.size());
    for (int i = 0; i < 2; ++i) {
      const Mine& m = mines[size_t(i)];
      rips.push_back({m.sector, first + 1 - i, uprightFrame(m.position, map.sectors[m.sector].up, m.facing, half), half, {}, false});
    }
  }
  for (Rip& p : rips) p.through = portalTransform(p.frame, rips[size_t(p.link)].frame);
}

// Whether a standing body is clear of walls, by all but `tolerance`.
bool World::roomFor(const Player& p, float tolerance) const {
  Box b = p.body();
  const Box& room = map.sectors[p.sector].box;
  for (int i = 0; i < 3; ++i)
    if (b.min[i] < room.min[i] - tolerance || b.max[i] > room.max[i] + tolerance) return false;
  Box shape{b.min - p.eye, b.max - p.eye};
  for (const Brush& brush : map.brushes)
    if (brush.sector == p.sector && penetrates(brush.solid, shape, p.eye, tolerance)) return false;
  bool clear = true;
  loose(p.sector, [&](const Solid& s, int, int) { clear = clear && !penetrates(s, shape, p.eye, tolerance); });
  return clear;
}

bool World::enterRip(const Rip& rip) {
  const Rip& exit = rips[size_t(rip.link)];
  Player p = player;
  p.sector = exit.sector;
  p.eye = point(rip.through, player.eye);
  p.velocity = direction(rip.through, player.velocity);
  // Both rips stand upright, so only the heading turns. The frame stays aligned
  // with the world, and whatever angle the rips are at goes into the yaw.
  V3 up = map.sectors[p.sector].up, heading = direction(rip.through, player.heading());
  p.frame = standingFrame(up);
  V3 left = direction(p.frame, {0, 1, 0}), ahead = direction(p.frame, {1, 0, 0});
  p.yaw = std::atan2(dot(heading, left), dot(heading, ahead));
  // The floor may be a little higher on the other side.
  for (float lift = 0; lift <= kStepHeight + 1e-3f; lift += 0.05f) {
    Player q = p;
    q.eye = p.eye + up * lift;
    if (!roomFor(q, 3 * kSlack)) continue;
    if (lift > 0) q.stepLag = std::min(q.stepLag + lift, kStepHeight);
    player = q;
    ++portalCrossings;
    emitOwn(Sound::kCross, 0.8f);
    if (rip.link < int(map.rips.size())) cues.push_back(Cue::kRip);
    events.push_back(rip.link < int(map.rips.size()) ? "rip " + map.rips[size_t(exit.link)].name : "rip mine");
    return true;
  }
  return false;
}

// Either the player or the rip may have moved, so the eye's side is compared in
// the rip's own coordinates before and after.
void World::crossRips(V3 oldEye, const std::vector<Rip>& before) {
  for (size_t i = 0; i < std::min(rips.size(), before.size()); ++i) {
    const Rip &was = before[i], &now = rips[i];
    if (now.sector != player.sector || was.sector != now.sector) continue;
    V3 a = oldEye - was.frame.center, b = player.eye - now.frame.center;
    float sa = dot(a, was.frame.normal), sb = dot(b, now.frame.normal);
    if (sa > 0 || sb <= 0) continue;  // only from the front
    float f = sa / (sa - sb);
    float side = dot(a, was.frame.right) * (1 - f) + dot(b, now.frame.right) * f;
    float high = dot(a, was.frame.up) * (1 - f) + dot(b, now.frame.up) * f;
    if (!now.opensAt(now.frame.center + now.frame.right * side + now.frame.up * high)) continue;
    if (enterRip(now)) return;
    // No room over there: the opening acts as a wall.
    player.eye = oldEye;
    player.velocity = player.velocity - now.frame.normal * dot(player.velocity, now.frame.normal);
    return;
  }
}

void World::throwMine() {
  if (player.sprinting || playerDead() || !player.mines) return;
  for (const Mine& m : mines)
    if (!m.armed) return;  // one in the air at a time
  if (mines.size() == 2 && !minesOpen()) {
    minesOpened_ = time;
    events.push_back("mines opened");
    cues.push_back(Cue::kMines);
    for (const Mine& o : mines) emit(Sound::kRipOpen, o.sector, o.position + map.sectors[size_t(o.sector)].up);
    updateRips();
    return;
  }
  if (minesOpen()) {
    minesOpened_ = -1;
    mines.clear();
    events.push_back("mines closed");
    emitOwn(Sound::kRipClose, 0.7f);
  }
  Mine m;
  V3 f = player.forward();
  RayHit clear = trace(player.sector, player.eye, f, 0.4f);
  m.sector = clear.sector;
  m.position = clear.position - direction(clear.turned, f) * 0.05f;
  m.velocity = direction(clear.turned, f * kMineSpeed + player.up() * 1.5f);
  m.facing = direction(clear.turned, player.heading());
  mines.push_back(m);
  emitOwn(Sound::kMineThrow, 0.7f);
  updateRips();
}

void World::moveMine(Mine& m, float dt) {
  V3 up = map.sectors[m.sector].up;
  m.velocity = m.velocity - up * (movement.gravity * dt);
  RayHit h = trace(m.sector, m.position, m.velocity, length(m.velocity) * dt);
  m.sector = h.sector;
  m.position = h.position + h.normal * kMineSize;
  m.velocity = direction(h.turned, m.velocity);
  m.facing = direction(h.turned, m.facing);
  if (length(h.normal) < 0.5f) return;
  up = map.sectors[m.sector].up;
  if (dot(h.normal, up) < kWalkable) {
    if (length(m.velocity) > 1) emit(Sound::kMineLand, m.sector, m.position, 0.5f);
    m.velocity = (m.velocity - h.normal * (2 * dot(m.velocity, h.normal))) * 0.35f;
    return;
  }
  // Through a portal the thrower's heading may end up tilted; the rip stands anyway.
  m.facing = normalize(m.facing - up * dot(m.facing, up));
  if (length(m.facing) < 0.5f) m.facing = direction(standingFrame(up), {1, 0, 0});
  if (settle(m, h.position)) {
    m.armed = true;
    m.velocity = {};
    events.push_back("mine armed");
    emit(Sound::kMineLand, m.sector, m.position + up * 0.2f);
  } else {
    events.push_back("mine fizzled");
  }
}

// Finds the nearest standing room for the opening, towards or away from the thrower.
bool World::settle(Mine& m, V3 floor) const {
  V3 up = map.sectors[m.sector].up, side = cross(up, m.facing);
  Player probe;
  probe.sector = m.sector;
  probe.frame = standingFrame(up);
  for (int i = 0; i < 60; ++i) {
    float back = float((i + 1) / 2) * (i % 2 ? 0.1f : -0.1f);
    V3 foot = floor - m.facing * back;
    RayHit ground = trace(m.sector, foot + up * 0.2f, -up, 0.4f);
    if (length(ground.normal) < 0.5f || ground.portalsCrossed || dot(ground.normal, up) < kWalkable) continue;
    foot = ground.position;
    bool clear = true;
    for (float depth : {-0.45f, 0.0f, 0.45f})
      for (float across : {-(kMineHalf - kPlayerRadius), 0.0f, kMineHalf - kPlayerRadius}) {
        probe.eye = foot + m.facing * depth + side * across + up * (kEyeHeight + 0.05f);
        clear = clear && roomFor(probe, 0.01f);
      }
    for (const Rip& r : rips) clear = clear && (r.sector != m.sector || length(r.frame.center - (foot + up * kMineHalf)) > r.half + kMineHalf);
    for (const Mine& o : mines) clear = clear && (!o.armed || o.sector != m.sector || length(o.position - foot) > 2 * kMineHalf);
    if (!clear) continue;
    m.position = foot;
    return true;
  }
  return false;
}

void World::look(float mouseRight, float mouseDown) {
  if (inScene()) return;
  player.yaw = std::remainder(player.yaw - mouseRight * 0.0022f, 6.283185307f);
  player.pitch = std::clamp(player.pitch - mouseDown * 0.0022f, -1.5f, 1.5f);
}

void World::sceneCamera(V3& eye, V3& look, int& sector) const {
  const Script& s = map.scripts[size_t(shot.script)];
  float t = std::clamp((time - shot.start) / shot.seconds, 0.0f, 1.0f);
  t = t * t * (3 - 2 * t) * .7f + t * .3f;  // starts and stops softly, but never stands still
  eye = s.position + (s.position2 - s.position) * t;
  look = s.follow == -2 ? player.eye - player.up() * .15f : s.follow >= 0 ? people[size_t(s.follow)].feet + map.sectors[size_t(map.people[size_t(s.follow)].sector)].up * (map.people[size_t(s.follow)].thing ? 0 : 1.3f) : s.look + (s.look2 - s.look) * t;
  sector = s.sector;
}

void World::turn(float left, float up) {
  if (inScene()) return;
  player.yaw = std::remainder(player.yaw + left, 6.283185307f);
  player.pitch = std::clamp(player.pitch + up, -1.5f, 1.5f);
}

void World::skipScene() {
  skipping_ = true;
  for (int i = 0; i < 60 * 60 && inScene(); ++i) step(1 / 60.f, {});
  skipping_ = false;
  events.push_back("scene skipped");
  talkingUntil = -100;
  cutShort = true;
  sounds.clear();
  spoken.clear();
  message.clear();
}

// True if the whole body could pass through the aperture as it stands now.
bool World::fits(const Portal& p) const {
  Box b = player.body();
  for (int i = 0; i < 3; ++i)
    if (i != p.axis && (b.min[i] < p.frame.center[i] - p.half - kSlack || b.max[i] > p.frame.center[i] + p.half + kSlack))
      return false;
  return true;
}

// The portal the player's body is currently sticking through, if any.
const Portal* World::occupiedPortal() const {
  Box b = player.body();
  for (const Portal& p : map.portals) {
    if (p.from != player.sector) continue;
    float plane = p.frame.center[p.axis];
    float through = p.maxSide ? b.max[p.axis] - plane : plane - b.min[p.axis];
    if (through > kSlack && fits(p)) return &p;
  }
  return nullptr;
}

// Something stopped motion along an axis.
void World::block(int axis, float delta) {
  player.velocity[axis] = 0;
  if (player.up()[axis] * delta < -1e-9f) player.grounded = true;
}

// Something with an arbitrary surface stopped motion along an axis.
void World::hitSurface(int axis, float delta, V3 normal) {
  V3 up = player.up();
  bool falling = up[axis] * delta < -1e-9f;
  if (falling && dot(normal, up) < kWalkable) {
    // Too steep to stand on: turn the fall into a slide along the surface.
    player.velocity = player.velocity - normal * std::min(0.0f, dot(player.velocity, normal));
    return;
  }
  block(axis, delta);
}

// Sweeps the body against brushes and intact walls of this room, and of the
// next room when part of the body is or will be through `doorway`.
Hit World::sweepSolids(V3 motion, const Portal* doorway) const {
  Hit first;
  Box body = player.body();
  Box shape{body.min - player.eye, body.max - player.eye};
  auto room = [&](int sector, const Box& s, V3 from, V3 along, const M4* back) {
    auto test = [&](const auto& solid) {
      Hit h = sweep(solid, s, from, along);
      if (h.t >= first.t) return;
      first = h;
      if (back) first.normal = direction(*back, h.normal);
    };
    for (const Brush& b : map.brushes)
      if (b.sector == sector) test(b.solid);
    loose(sector, [&](const Solid& s, int, int) { test(s); });
    for (size_t i = 0; i < guardBoxes_.size(); ++i)
      if (guardSectors_[i] == sector) test(guardBoxes_[i]);
  };
  room(player.sector, shape, player.eye, motion, nullptr);
  if (doorway) {
    V3 a = direction(doorway->through, shape.min), b = direction(doorway->through, shape.max);
    Box there;
    for (int i = 0; i < 3; ++i) { there.min[i] = std::min(a[i], b[i]); there.max[i] = std::max(a[i], b[i]); }
    room(doorway->to, there, point(doorway->through, player.eye), direction(doorway->through, motion),
         &map.portals[doorway->link].through);
  }
  return first;
}

// The far side of the next room also stops a body that reaches it through a
// portal. Its other sides lie outside the aperture.
void World::stopAtFarSide(int axis, float delta) {
  const Portal* p = occupiedPortal();
  if (!p || p->axis != axis || (delta > 0) != p->maxSide) return;
  const M4& back = map.portals[p->link].through;
  V3 a = point(back, map.sectors[p->to].box.min), b = point(back, map.sectors[p->to].box.max);
  Box body = player.body();
  float excess = p->maxSide ? body.max[axis] - std::max(a[axis], b[axis]) : body.min[axis] - std::min(a[axis], b[axis]);
  if (p->maxSide ? excess <= 0 : excess >= 0) return;
  player.eye[axis] -= excess;
  block(axis, delta);
}

void World::enter(const Portal& p) {
  V3 oldUp = player.up();
  player.eye = point(p.through, player.eye);
  player.velocity = direction(p.through, player.velocity);
  M4 rotation = p.through;
  for (int r = 0; r < 3; ++r) rotation.at(r, 3) = 0;
  player.frame = rotation * player.frame;
  for (float& v : player.frame.m) v = std::round(v);  // axis-aligned, so rounding error cannot build up
  player.sector = p.to;
  ++portalCrossings;
  emitOwn(Sound::kCross, 0.6f);
  events.push_back("portal " + p.name);
  V3 up = player.up();
  if (dot(up, oldUp) < 0.5f)
    for (int i = 0; i < 3; ++i)
      if (std::abs(up[i]) > 0.5f) events.push_back(std::string("gravity ") + (up[i] > 0 ? '-' : '+') + "xyz"[i]);
}

World::Move World::moveAxis(int axis, float delta, bool mayCross) {
  Move result = Move::kFree;
  const Box& room = map.sectors[player.sector].box;
  const Portal* doorway = occupiedPortal();
  Box b = player.body();
  float below = player.eye[axis] - b.min[axis], above = b.max[axis] - player.eye[axis];
  float target = player.eye[axis] + delta;
  const Portal* open = nullptr;

  float lo = room.min[axis] + below, hi = room.max[axis] - above;
  bool inDoorway = doorway && doorway->axis != axis;
  if (inDoorway) {  // the edges of the aperture, not the room, limit sideways motion
    lo = doorway->frame.center[axis] - doorway->half + below;
    hi = doorway->frame.center[axis] + doorway->half - above;
  }
  if (target < lo || target > hi) {
    bool maxSide = target > hi;
    if (!inDoorway)
      for (const Portal& p : map.portals)
        if (p.from == player.sector && p.axis == axis && p.maxSide == maxSide && fits(p)) open = &p;
    if (!open) {
      target = maxSide ? hi : lo;
      result = Move::kBlocked;
    }
  }
  V3 motion;
  motion[axis] = target - player.eye[axis];
  Hit hit = sweepSolids(motion, open ? open : doorway);
  if (hit.t < 1) {
    player.eye[axis] += motion[axis] * hit.t;
    hitSurface(axis, delta, hit.normal);
    result = Move::kBlocked;
  } else {
    player.eye[axis] = target;
    if (result == Move::kBlocked) block(axis, delta);
  }
  stopAtFarSide(axis, delta);
  if (open && (open->maxSide ? player.eye[axis] > room.max[axis] : player.eye[axis] < room.min[axis])) {
    if (mayCross) enter(*open);
    return Move::kCrossed;
  }
  return result;
}

// A blocked sideways move on the ground is retried from kStepHeight higher.
// This climbs stairs, and also ramps, one tiny stair per substep.
bool World::stepUp(int axis, int vertical, float delta, V3 velocity) {
  Player before = player;
  float sign = player.up()[vertical] > 0 ? 1.0f : -1.0f, start = player.eye[vertical];
  auto give = [&] { player = before; return false; };
  if (moveAxis(vertical, sign * kStepHeight, false) == Move::kCrossed) return give();
  float lifted = (player.eye[vertical] - start) * sign;
  if (moveAxis(axis, delta, false) == Move::kCrossed) return give();
  if (std::abs(player.eye[axis] - before.eye[axis]) < std::abs(delta) * 0.05f) return give();
  player.grounded = false;
  if (moveAxis(vertical, -sign * lifted, false) != Move::kBlocked || !player.grounded) return give();
  player.velocity = velocity;
  player.velocity[vertical] = 0;
  float rise = (player.eye[vertical] - start) * sign;
  if (rise > 0.1f) player.stepLag = std::min(player.stepLag + rise, kStepHeight);  // ramps need no smoothing
  return true;
}

// Keeps the feet on descending stairs and ramps instead of launching off them.
void World::stepDown(int vertical) {
  Player before = player;
  float sign = player.up()[vertical] > 0 ? 1.0f : -1.0f;
  if (moveAxis(vertical, -sign * kStepHeight, false) != Move::kBlocked || !player.grounded) {
    player = before;
    return;
  }
  float drop = (before.eye[vertical] - player.eye[vertical]) * sign;
  if (drop > 0.1f) player.stepLag = std::max(player.stepLag - drop, -kStepHeight);
}

void World::push(V3 offset) {
  V3 oldEye = player.eye;
  for (int axis = 0; axis < 3; ++axis)
    if (offset[axis] != 0 && moveAxis(axis, offset[axis]) == Move::kCrossed) return;
  crossRips(oldEye, rips);
}

void World::substep(float dt, const Input& input) {
  std::vector<Rip> before = rips;
  V3 oldEye = player.eye;
  time += dt;
  updateRips();
  guardBoxes_.clear();
  guardSectors_.clear();
  for (const Guard& g : guards)
    if (g.alive()) {
      guardBoxes_.push_back(guardBody(g));
      guardSectors_.push_back(g.sector);
    }
  if (reloading() && time >= player.readyAt) player.rounds = kCylinder;
  if (time - shotTime > 1 || player.weapon != Player::kBlaster) player.battery = std::min(1.0f, player.battery + kBatteryRefill * dt);
  V3 up = player.up();
  V3 wish = player.heading() * input.forward + player.right() * input.strafe;
  if (length(wish) > 1) wish = normalize(wish);
  if (playerDead() || darkAt >= 0) wish = {};
  float rise = dot(player.velocity, up);
  V3 run = player.velocity - up * rise;
  player.sprinting = input.sprint && length(wish) > 0.1f;
  float speed = input.sprint ? movement.sprint : input.walk ? movement.walk : movement.run;
  const bool aiming = input.aim && !player.sprinting && player.weapon < Player::kWrench && !reloading() && !playerDead() && !inScene();
  player.aim = std::clamp(player.aim + (aiming ? dt : -dt) / 0.16f, 0.0f, 1.0f);
  speed *= 1 - 0.40f * player.aim;
  if (bashEnds_ > 0 && time >= bashEnds_) {
    bashEnds_ = -1;
    if (player.weapon == Player::kWrench) takeWeapon(before_);
  }
  run = run + (wish * speed - run) * (1 - std::exp(-kResponse * dt));
  bool jump = input.jump && player.grounded && !playerDead();
  bool walking = player.grounded && !jump;
  if (jump) {
    emitOwn(Sound::kJump, 0.5f);
    rise = std::sqrt(2 * movement.gravity * movement.jumpHeight);
  }
  rise = std::clamp(rise - movement.gravity * dt, -kMaxFall, kMaxFall);
  player.velocity = run + up * rise;

  // Sideways first, then along gravity. Crossing a portal changes the axes, so
  // whatever is left waits for the next substep.
  int vertical = std::abs(up.x) > 0.5f ? 0 : std::abs(up.y) > 0.5f ? 1 : 2;
  bool wasGrounded = player.grounded;
  float falling = -rise;
  player.grounded = false;
  player.stepLag *= std::exp(-14 * dt);
  const float pace = wasGrounded && !playerDead() ? std::min(length(player.velocity - player.up() * dot(player.velocity, player.up())) / 1.85f, 1.5f) : 0.0f;
  player.bounce += (pace - player.bounce) * (1 - std::exp(-9 * dt));
  bool crossed = false;
  for (int axis : {(vertical + 1) % 3, (vertical + 2) % 3, vertical}) {
    float delta = player.velocity[axis] * dt, start = player.eye[axis];
    V3 velocity = player.velocity;
    Move move = moveAxis(axis, delta);
    crossed = move == Move::kCrossed;
    if (crossed) break;
    if (move == Move::kBlocked && walking && axis != vertical)
      stepUp(axis, vertical, delta - (player.eye[axis] - start), velocity);
  }
  if (walking && !crossed && !player.grounded) stepDown(vertical);

  if (player.grounded) {
    int steps = int(player.walked / kStride);
    player.walked += length(player.velocity) * dt;
    if (!wasGrounded && falling > 2.5f) emitOwn(Sound::kLand, std::min(falling / 8, 1.0f));
    // Walking is silent, as documented.
    else if (int(player.walked / kStride) != steps && !input.walk) emitOwn(Sound::kStep, player.sprinting ? 0.8f : 0.45f);
  }
  if (!playerDead()) {
    heart += heartRate(player.health) * dt;
    if (heart >= 1) {
      heart -= 1;
      // Barely there when healthy, hard to ignore when nearly dead.
      emitOwn(Sound::kHeartbeat, 0.12f + 0.88f * (1 - player.health / kPlayerHealth));
    }
  }
  if (!crossed) crossRips(oldEye, before);
  if (!mines.empty() && !mines.back().armed) {
    size_t fizzled = events.size();
    moveMine(mines.back(), dt);
    if (events.size() > fizzled && events.back() == "mine fizzled") mines.pop_back();
  }

  // The 1995 level floats in open sky. Nothing in it has a floor this low.
  if (player.sector == map.prototypeSector && player.grounded && !playerDead() &&
      player.feet().z < map.sectors[size_t(player.sector)].box.min.z + 0.05f) {
    events.push_back("fell out of the world");
    hurtPlayer(kPlayerHealth, {}, false);
  }

  // Enemies hold still during a scene, unless they are part of it.
  if (!inScene() || (spared && player.health > 5))
    for (size_t i = 0; i < guards.size(); ++i) updateGuard(int(i), dt);
  updateBolts(dt);
  updateDoors(dt);
  updateEvents(dt);

  for (size_t i = 0; i < map.triggers.size(); ++i) {
    const Trigger& t = map.triggers[i];
    if (triggerFired[i] || t.sector != player.sector || !overlaps(player.body(), t.box)) continue;
    triggerFired[i] = true;
    events.push_back("trigger " + t.name);
    happen(t.name);
  }
  for (const Exit& e : map.exits)
    if (leaveFor.empty() && !playerDead() && e.sector == player.sector && overlaps(player.body(), e.box)) {
      leaveFor = e.map;
      events.push_back("leaving for " + e.map);
    }
}

// [1995-verified] The program's own movement, apart from `ghost95`.
void World::step95(float dt, const Input& input) {
  time += dt;
  pending95_ += dt;
  const float step = Blocks95::kStep * (input.sprint ? 2.0f : 1.0f);
  for (; pending95_ >= Blocks95::kTick; pending95_ -= Blocks95::kTick) {
    V3 r = player.right(), f = player.forward();
    velocity95_ = velocity95_ + (r * input.strafe + f * input.forward + cross(r, f) * input.rise) * step;
    V3 eye = player.eye * Prototype95::kExactUnits;
    if (ghost95) {
      eye = eye + velocity95_;
    } else {
      if (gravity95) velocity95_.z -= Blocks95::kGravity;
      map.prototype->blocks.move(eye, velocity95_);
    }
    player.eye = eye * (1 / Prototype95::kExactUnits);
    if (!gravity95 || ghost95) velocity95_ = {};  // no drift without gravity
  }
}

void World::jump95() {
  if (gravity95 && !ghost95) velocity95_.z += Blocks95::kJump;  // in mid-air too, like the program
}

void World::step(float dt, const Input& input) {
  dt = std::clamp(dt, 0.0f, 0.1f);  // a long stall must not become one huge move
  if (map.exact95) return step95(dt, input);
  if (inScene() && (input.forward != 0 || input.strafe != 0 || input.jump || input.rise != 0)) return step(dt, {});
  const Player before = player;
  int n = std::max(1, int(std::ceil(dt / kMaxStep)));
  for (int i = 0; i < n; ++i) substep(dt / float(n), input);
  updateChunks(dt);
  watchIdle(dt, before);
}

RayHit World::trace(int sector, V3 origin, V3 dir, float range, Targets targets) const {
  RayHit hit;
  dir = normalize(dir);
  int skip = -1;  // the rip the ray has just come out of
  for (int hop = 0;; ++hop) {
    const Box& room = map.sectors[sector].box;
    float exit = 1e30f;
    int axis = 0;
    for (int i = 0; i < 3; ++i) {
      if (std::abs(dir[i]) < 1e-7f) continue;
      float t = ((dir[i] > 0 ? room.max[i] : room.min[i]) - origin[i]) / dir[i];
      if (t < exit) { exit = std::max(t, 0.0f); axis = i; }
    }
    Hit nearest;
    int wall = -1, door = -1;
    auto test = [&](const Solid& solid, int index, int leaf) {
      Hit h = sweep(solid, {}, origin, dir * exit);
      if (h.t < nearest.t) { nearest = h; wall = index; door = leaf; }
    };
    for (const Brush& b : map.brushes)
      if (b.sector == sector) test(b.solid, -1, -1);
    loose(sector, test);

    float reach = exit * nearest.t;
    int rip = -1;
    for (size_t i = 0; i < rips.size(); ++i) {
      const Rip& r = rips[i];
      float along = dot(dir, r.frame.normal);
      if (r.sector != sector || int(i) == skip || along < 1e-6f) continue;
      float t = dot(r.frame.center - origin, r.frame.normal) / along;
      V3 d = origin + dir * t - r.frame.center;
      if (t < 0 || t >= reach || !r.opensAt(r.frame.center + d)) continue;
      reach = t;
      rip = int(i);
    }
    // Bodies: the player is one box, guards have a box per hit location.
    bool self = false;
    int guard = -1;
    Zone zone = Zone::kTorso;
    V3 bodyNormal;
    auto testBox = [&](const Box& b, V3 o, V3 d) {
      float in = 0, out = reach;
      for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-7f) {
          if (o[i] < b.min[i] || o[i] > b.max[i]) return false;
          continue;
        }
        float t0 = (b.min[i] - o[i]) / d[i], t1 = (b.max[i] - o[i]) / d[i];
        in = std::max(in, std::min(t0, t1));
        out = std::min(out, std::max(t0, t1));
      }
      if (in >= out) return false;
      reach = in;
      bodyNormal = -dir;
      return true;
    };
    if (targets.player && sector == player.sector && !playerDead() && (hop > 0 || !targets.byPlayer))
      self = testBox(player.body(), origin, dir);
    if (targets.guards)
      for (size_t i = 0; i < guards.size(); ++i) {
        const Guard& g = guards[i];
        if (g.sector != sector || !g.alive() || (hop == 0 && int(i) == targets.byGuard)) continue;
        // Standing space: forward +x, left +y, up +z, feet at the origin.
        static const std::pair<Zone, Box> zones[] = {
            {Zone::kHead, {{-.13f, -.13f, 1.48f}, {.15f, .13f, 1.82f}}},
            {Zone::kTorso, {{-.18f, -.2f, .88f}, {.18f, .2f, 1.48f}}},
            {Zone::kArm, {{-.15f, .2f, .82f}, {.2f, .36f, 1.48f}}},
            {Zone::kArm, {{-.12f, -.36f, 1.0f}, {.46f, -.2f, 1.48f}}},
            {Zone::kLeg, {{-.22f, -.2f, 0}, {.26f, .2f, .88f}}}};
        M4 local = rigidInverse(guardPlace(g));
        V3 o = point(local, origin), d = direction(local, dir);
        static const std::pair<Zone, Box> beast[] = {
            {Zone::kHead, {{.42f, -.17f, .62f}, {.98f, .17f, 1.08f}}},
            {Zone::kTorso, {{-.72f, -.24f, .45f}, {.46f, .24f, 1.12f}}},
            {Zone::kLeg, {{-.70f, -.3f, 0}, {.45f, .3f, .5f}}}};
        if (g.beast) {
          for (const auto& [part, box] : beast)
            if (testBox(box, o, d)) { guard = int(i); zone = part; self = false; }
          continue;
        }
        for (const auto& [part, box] : zones)
          if (testBox(box, o, d)) { guard = int(i); zone = part; self = false; }
      }
    if (self || guard >= 0) rip = -1;
    hit.sector = sector;
    if (hit.distance + reach > range) {  // ends in mid-air
      hit.position = origin + dir * (range - hit.distance);
      hit.distance = range;
      return hit;
    }
    V3 at = origin + dir * reach;
    hit.position = at;
    hit.distance += reach;
    if (self || guard >= 0) {
      hit.self = self;
      hit.guard = guard;
      hit.zone = zone;
      hit.normal = bodyNormal;
      return hit;
    }
    if (rip < 0) {
      hit.wall = wall;
      hit.door = door;
      hit.normal = nearest.normal;
      if (nearest.t < 1) return hit;
      hit.normal = {};
      hit.normal[axis] = dir[axis] > 0 ? -1.0f : 1.0f;
    }
    if (hop == kMaxRayPortals) return hit;

    const M4* through = nullptr;
    int to = 0;
    if (rip >= 0) {
      through = &rips[size_t(rip)].through;
      skip = rips[size_t(rip)].link;
      to = rips[size_t(skip)].sector;
    } else {
      skip = -1;
      for (const Portal& p : map.portals) {
        V3 d = at - p.frame.center;
        if (p.from == sector && p.axis == axis && p.maxSide == (dir[axis] > 0) &&
            std::abs(dot(d, p.frame.right)) < p.half && std::abs(dot(d, p.frame.up)) < p.half) {
          through = &p.through;
          to = p.to;
        }
      }
    }
    if (!through) return hit;
    hit.normal = {};
    origin = point(*through, at);
    dir = direction(*through, dir);
    hit.turned = *through * hit.turned;
    sector = to;
    ++hit.portalsCrossed;
  }
}

}  // namespace prey
