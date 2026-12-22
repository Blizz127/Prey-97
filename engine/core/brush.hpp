// Convex solids: construction from planes, box sweeps and ray casts.
#pragma once
#include <vector>

#include "math.hpp"

namespace prey {

struct Box {
  V3 min, max;
};
inline bool overlaps(const Box& a, const Box& b) {
  for (int i = 0; i < 3; ++i)
    if (a.min[i] >= b.max[i] || a.max[i] <= b.min[i]) return false;
  return true;
}

struct Plane {
  V3 n;       // unit length, pointing out of the solid
  float d{};  // inside when dot(n, p) <= d
};

struct Solid {
  std::vector<Plane> faces;
  std::vector<std::vector<V3>> polygons;  // per face, counter-clockwise seen from outside
  std::vector<Plane> hull;  // faces plus bevels, so a swept box fits corners exactly
  Box bounds;
};

// Throws std::runtime_error if the planes do not bound a convex volume or if
// one of them does not contribute a face.
Solid makeSolid(std::vector<Plane> faces);
Solid makeSolid(const Box& box);
// The planes that really shape the solid; drops repeated ones and slivers.
std::vector<Plane> neededPlanes(std::vector<Plane> faces);

struct Hit {
  float t{1};  // fraction of the motion that is free
  V3 normal;   // zero if nothing was hit
};

// Sweeps `shape`, given relative to `from`, along `motion`. A point is a box of
// size zero. Contact within kContact of a face counts as touching, not inside.
constexpr float kContact = 1e-3f;
Hit sweep(const Solid& solid, const Box& shape, V3 from, V3 motion);
// The same against a plain box.
Hit sweep(const Box& box, const Box& shape, V3 from, V3 motion);
// True if the box is inside the solid by more than `tolerance`.
bool penetrates(const Solid& solid, const Box& shape, V3 at, float tolerance);

// Keeps the part of a convex polygon where dot(n, p) <= d.
std::vector<V3> clipPolygon(const std::vector<V3>& polygon, V3 n, float d);

}  // namespace prey
