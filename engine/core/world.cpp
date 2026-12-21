#include "world.hpp"

#include <algorithm>

namespace prey {
namespace {
constexpr float kSpeed = 4.0f;
constexpr float kResponse = 12.0f;  // how fast velocity approaches the wish, 1/s
constexpr float kGravity = 14.0f;
constexpr float kJumpSpeed = 4.6f;
constexpr float kMaxStep = 1.0f / 120.0f;
constexpr float kSlack = 1e-3f;
constexpr int kMaxRayPortals = 16;
}  // namespace

World::World(Map m) : map(std::move(m)) {
  player.sector = map.spawnSector;
  player.feet = map.spawnEye - V3{0, 0, kEyeHeight};
  player.feet.z = std::max(player.feet.z, map.sectors[player.sector].box.min.z);
  player.yaw = map.spawnYaw;
  wallHealth.assign(map.walls.size(), kWallHealth);
  triggerFired.assign(map.triggers.size(), false);
}

void World::look(float mouseRight, float mouseDown) {
  player.yaw = std::remainder(player.yaw - mouseRight * 0.0022f, 6.283185307f);
  player.pitch = std::clamp(player.pitch - mouseDown * 0.0022f, -1.5f, 1.5f);
}

Box World::playerBox() const {
  V3 f = player.feet;
  return {{f.x - kPlayerRadius, f.y - kPlayerRadius, f.z},
          {f.x + kPlayerRadius, f.y + kPlayerRadius, f.z + kPlayerHeight}};
}

bool World::fits(const Portal& p) const {
  V3 d = player.feet - p.frame.center;
  return std::abs(dot(d, p.frame.right)) <= p.half - kPlayerRadius + kSlack &&
         d.z >= -p.half - kSlack && d.z + kPlayerHeight <= p.half + kSlack;
}

// The portal whose doorway the player's body is currently straddling, if any.
const Portal* World::occupiedPortal() const {
  for (const Portal& p : map.portals) {
    if (p.from != player.sector || !fits(p)) continue;
    float gap = -dot(player.feet - p.frame.center, p.frame.normal);
    if (gap < kPlayerRadius - kSlack) return &p;
  }
  return nullptr;
}

void World::clampToWalls(int axis, float before) {
  for (size_t i = 0; i < map.walls.size(); ++i) {
    const DestructibleWall& w = map.walls[i];
    if (wallHealth[i] <= 0 || w.sector != player.sector || !overlaps(playerBox(), w.box)) continue;
    float low = axis == 2 ? 0 : kPlayerRadius, high = axis == 2 ? kPlayerHeight : kPlayerRadius;
    if (player.feet[axis] > before) {
      player.feet[axis] = w.box.min[axis] - high;
    } else {
      player.feet[axis] = w.box.max[axis] + low;
      if (axis == 2) player.grounded = true;
    }
    player.velocity[axis] = 0;
  }
}

// Returns true if the player went through a portal.
bool World::moveHorizontal(int axis, float delta) {
  const Box& room = map.sectors[player.sector].box;
  const Portal* doorway = occupiedPortal();
  float before = player.feet[axis];
  float target = before + delta;

  if (doorway && doorway->axis != axis) {
    // Standing in a doorway: the jambs, not the room, limit sideways motion.
    float c = doorway->frame.center[axis], reach = doorway->half - kPlayerRadius;
    target = std::clamp(target, c - reach, c + reach);
  } else {
    float lo = room.min[axis] + kPlayerRadius, hi = room.max[axis] - kPlayerRadius;
    if (target < lo || target > hi) {
      bool maxSide = target > hi;
      const Portal* open = nullptr;
      for (const Portal& p : map.portals)
        if (p.from == player.sector && p.axis == axis && p.maxSide == maxSide && fits(p)) open = &p;
      if (!open) {
        target = maxSide ? hi : lo;
        player.velocity[axis] = 0;
      } else if (maxSide ? target > room.max[axis] : target < room.min[axis]) {
        // The eye sits above the body centre, so the view switches rooms on
        // exactly the frame the eye crosses the aperture plane.
        player.feet[axis] = target;
        player.feet = point(open->through, player.feet);
        player.velocity = direction(open->through, player.velocity);
        V3 f = direction(open->through, forwardFrom(player.yaw, 0));
        player.yaw = std::atan2(f.y, f.x);
        player.sector = open->to;
        ++portalCrossings;
        events.push_back("portal " + open->name);
        return true;
      }
    }
  }
  player.feet[axis] = target;
  clampToWalls(axis, before);
  return false;
}

void World::moveVertical(float delta) {
  const Box& room = map.sectors[player.sector].box;
  float lo = room.min.z, hi = room.max.z - kPlayerHeight;
  if (const Portal* d = occupiedPortal()) {
    lo = std::max(lo, d->frame.center.z - d->half);
    hi = std::min(hi, d->frame.center.z + d->half - kPlayerHeight);
  }
  float before = player.feet.z;
  player.grounded = false;
  player.feet.z += delta;
  if (player.feet.z <= lo) {
    player.feet.z = lo;
    player.velocity.z = 0;
    player.grounded = true;
  } else if (player.feet.z > hi) {
    player.feet.z = hi;
    player.velocity.z = std::min(player.velocity.z, 0.0f);
  }
  clampToWalls(2, before);
}

void World::substep(float dt, const Input& input) {
  time += dt;
  V3 f = forwardFrom(player.yaw, 0), r{f.y, -f.x, 0};
  V3 wish = f * input.forward + r * input.strafe;
  if (length(wish) > 1) wish = normalize(wish);
  float blend = 1 - std::exp(-kResponse * dt);
  player.velocity.x += (wish.x * kSpeed - player.velocity.x) * blend;
  player.velocity.y += (wish.y * kSpeed - player.velocity.y) * blend;
  if (input.jump && player.grounded) player.velocity.z = kJumpSpeed;
  player.velocity.z -= kGravity * dt;

  // After a crossing the velocity axes may have changed, so the second axis
  // waits for the next substep.
  if (!moveHorizontal(0, player.velocity.x * dt)) moveHorizontal(1, player.velocity.y * dt);
  moveVertical(player.velocity.z * dt);

  for (size_t i = 0; i < map.triggers.size(); ++i) {
    const Trigger& t = map.triggers[i];
    if (triggerFired[i] || t.sector != player.sector || !overlaps(playerBox(), t.box)) continue;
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
          std::abs(dot(d, p.frame.right)) < p.half && std::abs(d.z) < p.half)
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
  RayHit hit = trace(player.sector, player.eye(), forwardFrom(player.yaw, player.pitch));
  if (hit.wall >= 0) {
    const std::string& name = map.walls[hit.wall].name;
    events.push_back((--wallHealth[hit.wall] > 0 ? "hit " : "destroyed ") + name);
  }
  return hit;
}

}  // namespace prey
