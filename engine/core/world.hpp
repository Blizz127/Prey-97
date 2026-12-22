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
constexpr float kStepHeight = 0.45f;   // stairs up to this high are walked up
constexpr float kWalkable = 0.7f;      // steepest floor: about 45 degrees
constexpr int kWallHealth = 3;

// Walk, run, sprint and jump height are the figures in the team's 1997 design
// document (3, 6 and 10 ft/s, 4 ft). See docs/EVIDENCE.md.
struct Movement {
  float walk{0.9144f}, run{1.8288f}, sprint{3.048f};
  float jumpHeight{1.2192f};
  float gravity{9.81f};  // not documented; ordinary Earth gravity
};

struct Input {
  float forward{}, strafe{};  // -1..1; strafe is positive to the right
  bool jump{}, walk{}, sprint{};  // running is the default gait
};

// The eye is the reference point: rooms switch exactly when it crosses a portal.
struct Player {
  int sector{};
  V3 eye, velocity;
  // Rotation from the player's own axes to the world. Its third column is the
  // player's up; gravity pulls the other way. Portals rotate it, so yaw and
  // pitch, which are relative to it, never jump. Always axis-aligned, and its
  // up always matches the room: gravity belongs to rooms, not to the player.
  M4 frame;
  float yaw{}, pitch{};
  bool grounded{}, sprinting{};
  float walked{};  // distance covered on foot, drives the leg animation
  float stepLag{};  // how far the drawn eye trails behind after a stair; fades out

  V3 up() const { return direction(frame, {0, 0, 1}); }
  V3 viewEye() const { return eye - up() * stepLag; }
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
  int wall{-1};  // destructible wall index, or -1 for anything else
  V3 normal;     // of the surface that was hit
  int portalsCrossed{};
  bool self{};   // the ray came back through a portal and hit the player
  M4 turned;     // rotation picked up from the portals on the way
};

// A free-standing portal as it is right now.
struct Rip {
  int sector{}, link{};
  PortalFrame frame;
  float half{};
  M4 through;  // the same for both sides
};

struct Mine {
  int sector{};
  V3 position, velocity, facing;
  bool armed{};
};

class World {
 public:
  explicit World(Map map);

  void look(float mouseRight, float mouseDown);
  void step(float dt, const Input& input);
  // Moves the player by a world-space offset through normal collision and portals.
  void push(V3 offset);
  static constexpr float kEndless = 1e30f;
  RayHit trace(int sector, V3 origin, V3 dir, float range = kEndless, bool seeSelf = false) const;
  RayHit fire();  // does nothing while sprinting

  Map map;
  Player player;
  Movement movement;
  // Throws a portal mine. Where two have landed, a linked pair of rips opens.
  // A third mine closes the pair and starts a new one.
  void throwMine();

  std::vector<Rip> rips;    // those of the map, then the mines' pair if open
  std::vector<Mine> mines;  // at most two
  float selfHitTime{-100};  // when the player last shot themselves
  std::vector<int> wallHealth;
  std::vector<bool> triggerFired;
  std::vector<std::string> events;  // appended to; the host drains it
  float time{};
  int portalCrossings{};

 private:
  void updateRips();
  void moveMine(Mine& mine, float dt);
  bool settle(Mine& mine, V3 floor) const;
  bool roomFor(const Player& p, float tolerance) const;
  void crossRips(V3 oldEye, const std::vector<Rip>& before);
  bool enterRip(const Rip& rip);
  enum class Move { kFree, kBlocked, kCrossed };

  void substep(float dt, const Input& input);
  // With mayCross false the player stays put, half way, instead of changing room.
  Move moveAxis(int axis, float delta, bool mayCross = true);
  bool stepUp(int axis, int vertical, float delta, V3 velocity);
  void stepDown(int vertical);
  Hit sweepSolids(V3 motion, const Portal* doorway) const;
  void stopAtFarSide(int axis, float delta);
  void block(int axis, float delta);
  void hitSurface(int axis, float delta, V3 normal);
  void enter(const Portal& p);
  bool fits(const Portal& p) const;
  const Portal* occupiedPortal() const;

  float minesOpened_{};
  std::vector<Solid> wallSolids_;
};

}  // namespace prey
