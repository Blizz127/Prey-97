// Game simulation: player movement, portal traversal, triggers, breakable walls.
// Has no rendering or platform dependency, so all of it is unit-testable.
#pragma once
#include <string>
#include <vector>

#include "map.hpp"

namespace prey {

constexpr float kPlayerRadius = 0.35f;
constexpr float kPlayerHeight = 1.8f;
constexpr float kEyeHeight = 1.7f;
constexpr int kWallHealth = 3;

struct Input {
  float forward{}, strafe{};  // -1..1; strafe is positive to the right
  bool jump{};
};

// The eye is the reference point: rooms switch exactly when it crosses a portal.
struct Player {
  int sector{};
  V3 eye, velocity;
  // Rotation from the player's own axes to the world. Its third column is the
  // player's up; gravity pulls the other way. Portals rotate it, so yaw and
  // pitch, which are relative to it, never jump. Always axis-aligned.
  M4 frame;
  float yaw{}, pitch{};
  bool grounded{};

  V3 up() const { return direction(frame, {0, 0, 1}); }
  V3 feet() const { return eye - up() * kEyeHeight; }
  V3 forward() const { return direction(frame, forwardFrom(yaw, pitch)); }
  V3 heading() const { return direction(frame, forwardFrom(yaw, 0)); }  // forward without pitch
  V3 right() const { return cross(heading(), up()); }
  Box body() const;
};

struct RayHit {
  int sector{};
  V3 position;
  float distance{};
  int wall{-1};  // destructible wall index, or -1 for the room shell
  int portalsCrossed{};
};

class World {
 public:
  explicit World(Map map);

  void look(float mouseRight, float mouseDown);
  void step(float dt, const Input& input);
  // Moves the player by a world-space offset through normal collision and portals.
  void push(V3 offset);
  RayHit trace(int sector, V3 origin, V3 dir) const;
  RayHit fire();

  Map map;
  Player player;
  std::vector<int> wallHealth;
  std::vector<bool> triggerFired;
  std::vector<std::string> events;  // appended to; the host drains it
  float time{};
  int portalCrossings{};

 private:
  void substep(float dt, const Input& input);
  bool moveAxis(int axis, float delta);
  void collideSolids(int axis, float delta);
  void block(int axis, float delta);
  void enter(const Portal& p);
  bool fits(const Portal& p) const;
  const Portal* occupiedPortal() const;
};

}  // namespace prey
