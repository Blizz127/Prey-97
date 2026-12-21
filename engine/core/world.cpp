#include "world.hpp"

#include <algorithm>

namespace prey {
namespace {
constexpr float kSpeed = 4.0f;
constexpr float kResponse = 12.0f;  // how fast velocity approaches the wish, 1/s
constexpr float kGravity = 14.0f;
constexpr float kJumpSpeed = 4.6f;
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

// Pushes the body back out of solids. The part of the body that is through a
// portal collides with the other room, brought into this room's space.
void World::collideSolids(int axis, float delta) {
  if (delta == 0) return;
  auto stopAt = [&](float faceMin, float faceMax) {
    Box b = player.body();
    player.eye[axis] += delta > 0 ? faceMin - b.max[axis] : faceMax - b.min[axis];
    block(axis, delta);
  };
  auto solid = [&](const Box& box) {
    Box b = player.body();
    // Resting contact must not count, or sliding along a face would eject us.
    for (int i = 0; i < 3; ++i) { b.min[i] += kSlack; b.max[i] -= kSlack; }
    if (overlaps(b, box)) stopAt(box.min[axis], box.max[axis]);
  };
  for (size_t i = 0; i < map.walls.size(); ++i)
    if (wallHealth[i] > 0 && map.walls[i].sector == player.sector) solid(map.walls[i].box);

  const Portal* p = occupiedPortal();
  if (!p) return;
  const M4& back = map.portals[p->link].through;
  auto bring = [&](const Box& box) {
    V3 a = point(back, box.min), b = point(back, box.max);
    Box r;
    for (int i = 0; i < 3; ++i) { r.min[i] = std::min(a[i], b[i]); r.max[i] = std::max(a[i], b[i]); }
    return r;
  };
  for (size_t i = 0; i < map.walls.size(); ++i)
    if (wallHealth[i] > 0 && map.walls[i].sector == p->to) solid(bring(map.walls[i].box));
  // The far side of the other room also stops us; its sides are outside the aperture.
  if (p->axis == axis && (delta > 0) == p->maxSide) {
    Box room = bring(map.sectors[p->to].box), b = player.body();
    if (p->maxSide ? b.max[axis] > room.max[axis] : b.min[axis] < room.min[axis])
      stopAt(room.max[axis], room.min[axis]);
  }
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

// Returns true if the player went through a portal.
bool World::moveAxis(int axis, float delta) {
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
      block(axis, delta);
    }
  }
  player.eye[axis] = target;
  collideSolids(axis, delta);
  if (open && (open->maxSide ? player.eye[axis] > room.max[axis] : player.eye[axis] < room.min[axis])) {
    enter(*open);
    return true;
  }
  return false;
}

void World::push(V3 offset) {
  for (int axis = 0; axis < 3; ++axis)
    if (offset[axis] != 0 && moveAxis(axis, offset[axis])) return;
}

void World::substep(float dt, const Input& input) {
  time += dt;
  V3 up = player.up();
  V3 wish = player.heading() * input.forward + player.right() * input.strafe;
  if (length(wish) > 1) wish = normalize(wish);
  float rise = dot(player.velocity, up);
  V3 run = player.velocity - up * rise;
  run = run + (wish * kSpeed - run) * (1 - std::exp(-kResponse * dt));
  if (input.jump && player.grounded) rise = kJumpSpeed;
  rise = std::clamp(rise - kGravity * dt, -kMaxFall, kMaxFall);
  player.velocity = run + up * rise;

  // Sideways first, then along gravity. Crossing a portal changes the axes, so
  // whatever is left waits for the next substep.
  int vertical = std::abs(up.x) > 0.5f ? 0 : std::abs(up.y) > 0.5f ? 1 : 2;
  player.grounded = false;
  for (int axis : {(vertical + 1) % 3, (vertical + 2) % 3, vertical})
    if (moveAxis(axis, player.velocity[axis] * dt)) break;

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
    int wall = -1;
    float best = exit;
    for (size_t w = 0; w < map.walls.size(); ++w) {
      if (map.walls[w].sector != sector || wallHealth[w] <= 0) continue;
      const Box& b = map.walls[w].box;
      float in = 0, out = best;
      for (int i = 0; i < 3; ++i) {
        if (std::abs(dir[i]) < 1e-7f) {
          if (origin[i] < b.min[i] || origin[i] > b.max[i]) out = -1;
          continue;
        }
        float t0 = (b.min[i] - origin[i]) / dir[i], t1 = (b.max[i] - origin[i]) / dir[i];
        in = std::max(in, std::min(t0, t1));
        out = std::min(out, std::max(t0, t1));
      }
      if (in < out && in < best) { best = in; wall = int(w); }
    }
    V3 at = origin + dir * best;
    hit.sector = sector;
    hit.position = at;
    hit.distance += best;
    hit.wall = wall;
    if (wall >= 0 || hop == kMaxRayPortals) return hit;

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
  RayHit hit = trace(player.sector, player.eye, player.forward());
  if (hit.wall >= 0) {
    const std::string& name = map.walls[hit.wall].name;
    events.push_back((--wallHealth[hit.wall] > 0 ? "hit " : "destroyed ") + name);
  }
  return hit;
}

}  // namespace prey
