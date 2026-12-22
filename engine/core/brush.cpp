#include "brush.hpp"

#include <algorithm>
#include <stdexcept>

namespace prey {
namespace {

constexpr float kHuge = 4096;

// How far the nearest point of the box lies in front of the plane.
float ahead(const Plane& p, const Box& shape, V3 at) {
  float s = dot(p.n, at) - p.d;
  for (int i = 0; i < 3; ++i) s += std::min(p.n[i] * shape.min[i], p.n[i] * shape.max[i]);
  return s;
}

}  // namespace

std::vector<V3> clipPolygon(const std::vector<V3>& polygon, V3 n, float d) {
  constexpr float kOn = 1e-4f;
  std::vector<V3> out;
  bool cut = false;
  for (size_t i = 0; i < polygon.size(); ++i) {
    V3 a = polygon[i], b = polygon[(i + 1) % polygon.size()];
    float da = dot(n, a) - d, db = dot(n, b) - d;
    if (da <= kOn) out.push_back(a);
    else cut = true;
    if ((da > kOn && db < -kOn) || (da < -kOn && db > kOn)) {
      // Always interpolate from the same end, so faces sharing an edge agree.
      out.push_back(da < db ? a + (b - a) * (da / (da - db)) : b + (a - b) * (db / (db - da)));
    }
  }
  if (cut && out.size() < 3) out.clear();
  return out;
}

Solid makeSolid(std::vector<Plane> faces) {
  Solid s;
  s.faces = std::move(faces);
  // Float precision is relative to the size of the numbers involved. The first
  // pass clips huge polygons to find the rough extent, the second starts from
  // polygons just larger than the solid, which makes the corners accurate.
  V3 middle;
  float reach = kHuge * 2;
  for (int pass = 0; pass < 2; ++pass) {
    s.polygons.clear();
    s.bounds = {{kHuge, kHuge, kHuge}, {-kHuge, -kHuge, -kHuge}};
    for (size_t f = 0; f < s.faces.size(); ++f) {
      const Plane& p = s.faces[f];
      V3 u = normalize(cross(std::abs(p.n.z) > 0.7f ? V3{1, 0, 0} : V3{0, 0, 1}, p.n)), v = cross(p.n, u);
      V3 c = middle + p.n * (p.d - dot(p.n, middle));
      std::vector<V3> poly{c - u * reach - v * reach, c + u * reach - v * reach, c + u * reach + v * reach,
                           c - u * reach + v * reach};
      for (size_t g = 0; g < s.faces.size() && !poly.empty(); ++g)
        if (g != f) poly = clipPolygon(poly, s.faces[g].n, s.faces[g].d);
      if (poly.size() < 3) throw std::runtime_error("brush is not convex, or has a redundant plane");
      for (V3 q : poly)
        for (int i = 0; i < 3; ++i) {
          if (std::abs(q[i]) > kHuge) throw std::runtime_error("brush is not closed");
          s.bounds.min[i] = std::min(s.bounds.min[i], q[i]);
          s.bounds.max[i] = std::max(s.bounds.max[i], q[i]);
        }
      s.polygons.push_back(std::move(poly));
    }
    middle = (s.bounds.min + s.bounds.max) * 0.5f;
    reach = length(s.bounds.max - s.bounds.min) + 1;
  }
  if (s.faces.size() < 4) throw std::runtime_error("brush needs at least four planes");

  s.hull = s.faces;
  auto bevel = [&](V3 n) {
    if (length(n) < 1e-3f) return;
    n = normalize(n);
    for (const Plane& p : s.hull)
      if (dot(p.n, n) > 0.9999f) return;
    float d = -1e30f;
    for (const auto& poly : s.polygons)
      for (V3 q : poly) d = std::max(d, dot(n, q));
    s.hull.push_back({n, d});
  };
  for (int i = 0; i < 3; ++i) {
    V3 axis;
    axis[i] = 1;
    bevel(axis);
    bevel(-axis);
  }
  // A supporting plane never cuts the solid, so adding both directions is safe.
  for (const auto& poly : s.polygons)
    for (size_t i = 0; i < poly.size(); ++i)
      for (int a = 0; a < 3; ++a) {
        V3 axis;
        axis[a] = 1;
        V3 n = cross(normalize(poly[(i + 1) % poly.size()] - poly[i]), axis);
        bevel(n);
        bevel(-n);
      }
  return s;
}

Solid makeSolid(const Box& b) {
  std::vector<Plane> faces;
  for (int i = 0; i < 3; ++i) {
    V3 n;
    n[i] = 1;
    faces.push_back({n, b.max[i]});
    faces.push_back({-n, -b.min[i]});
  }
  return makeSolid(std::move(faces));
}

// Whether the swept shape comes anywhere near a box: cheap, and usually false.
static bool approaches(const Box& box, const Box& shape, V3 from, V3 motion) {
  for (int i = 0; i < 3; ++i) {
    float lo = from[i] + shape.min[i] + std::min(motion[i], 0.0f), hi = from[i] + shape.max[i] + std::max(motion[i], 0.0f);
    if (lo > box.max[i] + kContact || hi < box.min[i] - kContact) return false;
  }
  return true;
}

Hit sweep(const Box& box, const Box& shape, V3 from, V3 motion) {
  if (!approaches(box, shape, from, motion)) return {};
  float enter = -1, exit = 1;
  V3 normal;
  bool outside = false;
  for (int i = 0; i < 3; ++i)
    for (float side : {-1.0f, 1.0f}) {
      // How far the shape is in front of this face, now and at the end.
      float a = side > 0 ? from[i] + shape.min[i] - box.max[i] : box.min[i] - from[i] - shape.max[i];
      float step = side * motion[i], b = a + step;
      if (a >= -kContact) {
        outside = true;
        if (step >= -1e-9f || b >= 0) return {};
        float t = std::max(a, 0.0f) / (std::max(a, 0.0f) - b);
        if (t > enter) {
          enter = t;
          normal = {};
          normal[i] = side;
        }
      } else if (b > 0) {
        exit = std::min(exit, a / (a - b));
      }
    }
  if (!outside || enter >= exit) return {};
  return {enter, normal};
}

Hit sweep(const Solid& solid, const Box& shape, V3 from, V3 motion) {
  if (!approaches(solid.bounds, shape, from, motion)) return {};
  float enter = -1, exit = 1;
  V3 normal;
  bool outside = false;
  for (const Plane& p : solid.hull) {
    float a = ahead(p, shape, from), step = dot(p.n, motion), b = a + step;
    if (a >= -kContact) {
      outside = true;
      if (step >= -1e-9f || b >= 0) return {};
      float t = std::max(a, 0.0f) / (std::max(a, 0.0f) - b);
      if (t > enter) { enter = t; normal = p.n; }
    } else if (b > 0) {
      exit = std::min(exit, a / (a - b));
    }
  }
  // Starting inside is not a hit, so nothing can get stuck for good.
  if (!outside || enter >= exit) return {};
  return {enter, normal};
}

bool penetrates(const Solid& solid, const Box& shape, V3 at, float tolerance) {
  for (const Plane& p : solid.hull)
    if (ahead(p, shape, at) >= -tolerance) return false;
  return true;
}

}  // namespace prey
