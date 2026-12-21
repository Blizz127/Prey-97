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

struct Player {
  int sector{};
  V3 feet, velocity;
  float yaw{}, pitch{};
  bool grounded{};
  V3 eye() const { return feet + V3{0, 0, kEyeHeight}; }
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
  bool moveHorizontal(int axis, float delta);
  void moveVertical(float delta);
  void clampToWalls(int axis, float before);
  bool fits(const Portal& p) const;
  const Portal* occupiedPortal() const;
  Box playerBox() const;
};

}  // namespace prey
