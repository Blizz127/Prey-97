// [1995-verified] Moving through the 1995 map as its program does (PlayerTryMove_ and the
// routines it calls). Everything here is in map units, 100 updates a second.
#pragma once
#include <vector>

#include "math.hpp"

namespace prey {

struct Blocks95 {
  struct Node {
    V3 normal;
    float d{};               // distance of a point = dot(normal, point) + d
    int front{-1}, back{-1};  // no front: open space. No back: inside a solid block
    int block{-1};            // that block
  };
  std::vector<Node> nodes;               // the first is the root
  std::vector<std::vector<int>> blocks;  // the nodes whose planes are a block's walls

  static constexpr float kTick = 0.01f;
  static constexpr float kStep = 300;      // added per update by a held key, twice that when running
  static constexpr float kMaxStep = 600;   // the furthest one update can go
  static constexpr float kGravity = 120;   // added to the downward step per update
  static constexpr float kJump = 1000;

  // The block a ball touches, or -1. Touching a solid that has no block counts as open, as in the program.
  int touching(V3 center, float radius) const { return touching(0, center, radius); }

  // One update: moves the eye by `velocity`, sliding along walls. The body is two balls, one
  // for the head and a small one for the feet. Bumping leaves 70% of the speed.
  void move(V3& eye, V3& velocity) const;

 private:
  int touching(int node, V3 center, float radius) const;
  void collect(int node, V3 center, float radius, std::vector<int>& out) const;
  void slide(V3 from, V3 eye, float radius, V3& velocity) const;
};

}  // namespace prey
