// A controller, laid out like the console shooters that everybody knows: left stick walks, right
// stick looks, left trigger aims, right trigger fires. No SDL here, so that it can be tested.
#pragma once
#include <iosfwd>
#include <string>

#include "../core/world.hpp"

namespace prey {

struct Controls {
  int look{5};           // controller, 1..10
  int mouse{5};          // mouse, 1..10
  bool invert{};         // looking up by pulling back, on the controller
  int assist{2};         // help with aiming on the controller: 0 none, 1 little, 2 normal
  bool rumble{true};
  float mouseScale() const { return mouse <= 5 ? 0.35f + 0.13f * float(mouse) : 1.0f + 0.25f * float(mouse - 5); }
};
Controls readControls(std::istream& in);  // unknown lines are left out
void writeControls(std::ostream& out, const Controls& c);

struct Stick { float x{}, y{}; };
// Nothing near the middle, where worn sticks rest, and everything a little before the rim.
Stick deadzone(Stick raw, float inner, float outer = 0.96f);

// One frame of a controller's sticks and triggers, each -1..1 or 0..1; y grows downwards.
struct PadState {
  Stick left, right;
  float aim{}, fire{};
};

class PadLook {
 public:
  // Turns the player for this frame. Moves `state` into look, with help on the way.
  void update(World& world, const PadState& state, const Controls& c, float dt);
  // How far the nearest enemy that can be seen is off the middle of the view, in radians.
  struct Mark { bool found{}; int guard{-1}; float yaw{}, pitch{}, off{}, wide{}; };
  static Mark nearest(const World& world);

 private:
  float rim_{};               // seconds with the stick at the rim: the turn quickens
  int held_{-1};              // whom the help follows
  float lastYaw_{}, lastPitch_{};
  bool aimed_{};
  float snap_{};              // seconds left of the pull at the moment of aiming
};

}  // namespace prey
