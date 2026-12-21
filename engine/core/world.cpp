#include "world.hpp"

#include <algorithm>

namespace prey {
namespace {
constexpr float kResponse = 12.0f;  // how fast velocity approaches the wish, 1/s
constexpr float kMaxFall = 22.0f;  // endless falls need a limit
constexpr float kMaxStep = 1.0f / 120.0f;
constexpr float kSlack = 1e-3f;
constexpr int kMaxRayPortals = 16;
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
  wallHealth.assign(map.walls.size(), kWallHealth);
  for (const DestructibleWall& w : map.walls) wallSolids_.push_back(makeSolid(w.box));
  triggerFired.assign(map.triggers.size(), false);
}

void World::look(float mouseRight, float mouseDown) {
  player.yaw = std::remainder(player.yaw - mouseRight * 0.0022f, 6.283185307f);
  player.pitch = std::clamp(player.pitch - mouseDown * 0.0022f, -1.5f, 1.5f);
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
    auto test = [&](const Solid& solid) {
      Hit h = sweep(solid, s, from, along);
      if (h.t >= first.t) return;
      first = h;
      if (back) first.normal = direction(*back, h.normal);
    };
    for (const Brush& b : map.brushes)
      if (b.sector == sector) test(b.solid);
    for (size_t i = 0; i < map.walls.size(); ++i)
      if (map.walls[i].sector == sector && wallHealth[i] > 0) test(wallSolids_[i]);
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
  for (int axis = 0; axis < 3; ++axis)
    if (offset[axis] != 0 && moveAxis(axis, offset[axis]) == Move::kCrossed) return;
}

void World::substep(float dt, const Input& input) {
  time += dt;
  V3 up = player.up();
  V3 wish = player.heading() * input.forward + player.right() * input.strafe;
  if (length(wish) > 1) wish = normalize(wish);
  float rise = dot(player.velocity, up);
  V3 run = player.velocity - up * rise;
  player.sprinting = input.sprint && length(wish) > 0.1f;
  float speed = input.sprint ? movement.sprint : input.walk ? movement.walk : movement.run;
  run = run + (wish * speed - run) * (1 - std::exp(-kResponse * dt));
  bool walking = player.grounded && !input.jump;
  if (input.jump && player.grounded) rise = std::sqrt(2 * movement.gravity * movement.jumpHeight);
  rise = std::clamp(rise - movement.gravity * dt, -kMaxFall, kMaxFall);
  player.velocity = run + up * rise;

  // Sideways first, then along gravity. Crossing a portal changes the axes, so
  // whatever is left waits for the next substep.
  int vertical = std::abs(up.x) > 0.5f ? 0 : std::abs(up.y) > 0.5f ? 1 : 2;
  player.grounded = false;
  player.stepLag *= std::exp(-14 * dt);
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

  for (size_t i = 0; i < map.triggers.size(); ++i) {
    const Trigger& t = map.triggers[i];
    if (triggerFired[i] || t.sector != player.sector || !overlaps(player.body(), t.box)) continue;
    triggerFired[i] = true;
    events.push_back("trigger " + t.name);
  }
}

void World::step(float dt, const Input& input) {
  dt = std::clamp(dt, 0.0f, 0.1f);  // a long stall must not become one huge move
  int n = std::max(1, int(std::ceil(dt / kMaxStep)));
  for (int i = 0; i < n; ++i) substep(dt / float(n), input);
}

RayHit World::trace(int sector, V3 origin, V3 dir) const {
  RayHit hit;
  dir = normalize(dir);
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
    int wall = -1;
    auto test = [&](const Solid& solid, int index) {
      Hit h = sweep(solid, {}, origin, dir * exit);
      if (h.t < nearest.t) { nearest = h; wall = index; }
    };
    for (const Brush& b : map.brushes)
      if (b.sector == sector) test(b.solid, -1);
    for (size_t w = 0; w < map.walls.size(); ++w)
      if (map.walls[w].sector == sector && wallHealth[w] > 0) test(wallSolids_[w], int(w));

    V3 at = origin + dir * (exit * nearest.t);
    hit.sector = sector;
    hit.position = at;
    hit.distance += exit * nearest.t;
    hit.wall = wall;
    hit.normal = nearest.normal;
    if (nearest.t < 1 || hop == kMaxRayPortals) return hit;
    hit.normal = {};
    hit.normal[axis] = dir[axis] > 0 ? -1.0f : 1.0f;

    const Portal* open = nullptr;
    for (const Portal& p : map.portals) {
      V3 d = at - p.frame.center;
      if (p.from == sector && p.axis == axis && p.maxSide == (dir[axis] > 0) &&
          std::abs(dot(d, p.frame.right)) < p.half && std::abs(dot(d, p.frame.up)) < p.half)
        open = &p;
    }
    if (!open) return hit;
    origin = point(open->through, at);
    dir = direction(open->through, dir);
    sector = open->to;
    ++hit.portalsCrossed;
  }
}

RayHit World::fire() {
  if (player.sprinting) return {};
  RayHit hit = trace(player.sector, player.eye, player.forward());
  if (hit.wall >= 0) {
    const std::string& name = map.walls[hit.wall].name;
    events.push_back((--wallHealth[hit.wall] > 0 ? "hit " : "destroyed ") + name);
  }
  return hit;
}

}  // namespace prey
