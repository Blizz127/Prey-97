#include "blocks95.hpp"

#include <algorithm>

namespace prey {

int Blocks95::touching(int at, V3 center, float radius) const {
  while (at >= 0) {
    const Node& n = nodes[size_t(at)];
    float away = dot(n.normal, center) + n.d;
    if (away > radius) {
      at = n.front;
    } else if (n.back < 0) {
      return n.block;
    } else if (away < -radius) {
      at = n.back;
    } else {
      if (int hit = touching(n.back, center, radius); hit >= 0) return hit;
      at = n.front;
    }
  }
  return -1;
}

void Blocks95::collect(int at, V3 center, float radius, std::vector<int>& out) const {
  while (at >= 0) {
    const Node& n = nodes[size_t(at)];
    float away = dot(n.normal, center) + n.d;
    if (away < -radius) {
      if (n.back < 0) out.push_back(at);
      at = n.back;
    } else {
      if (away <= radius) {
        if (n.back < 0) out.push_back(at);
        else collect(n.back, center, radius, out);
      }
      at = n.front;
    }
  }
}

void Blocks95::slide(V3 from, V3 eye, float radius, V3& velocity) const {
  std::vector<int> hits;
  collect(0, from + velocity, radius, hits);
  if (hits.empty()) return;

  // Every wall of every block it would touch, nearest to the eye first. Walls the eye is
  // behind, or all but touching, are not tried. Of equal ones the later goes first.
  struct Wall { float away; const Node* node; };
  std::vector<Wall> walls;
  for (int hit : hits) {
    int block = nodes[size_t(hit)].block;
    if (block < 0) continue;
    for (int i : blocks[size_t(block)]) {
      const Node& n = nodes[size_t(i)];
      float away = dot(n.normal, eye) + n.d;
      if (away <= radius - 50) continue;
      auto at = std::find_if(walls.begin(), walls.end(), [&](const Wall& w) { return away <= w.away; });
      walls.insert(at, {away, &n});
    }
  }
  // Slide along the first one that gives a free path.
  for (const Wall& w : walls) {
    V3 along = velocity - w.node->normal * dot(w.node->normal, velocity);
    if (touching(from + along, radius) >= 0) continue;
    velocity = along * 0.7f;
    return;
  }
  velocity = {};
}

void Blocks95::move(V3& eye, V3& velocity) const {
  constexpr float kFeetBelowEye = 10000, kFeetRadius = 200, kHeadRadius = 1800;
  if (nodes.empty()) return;
  float speed = length(velocity);
  if (speed > kMaxStep) velocity = velocity * (kMaxStep / speed);
  slide(eye - V3{0, 0, kFeetBelowEye}, eye, kFeetRadius, velocity);
  slide(eye, eye, kHeadRadius, velocity);
  eye = eye + velocity;
}

}  // namespace prey
