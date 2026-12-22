// Shared math for the gpu98 runtime.
// World space is right-handed with Z up. View space is x=right, y=up, z=forward,
// and projections use the D3D12/Vulkan/Metal [0,1] depth range.
#pragma once
#include <array>
#include <cmath>

namespace prey {

struct V3 {
  float x{}, y{}, z{};
  float& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
  float operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 mul(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
// A zero vector stays zero: "no input" must never turn into a direction.
inline V3 normalize(V3 a) {
  float n = length(a);
  return n > 1e-8f ? a * (1.0f / n) : V3{};
}

struct V4 { float x{}, y{}, z{}, w{}; };

// Column-major storage, column vectors: clip = proj * view * world.
struct M4 {
  std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float& at(int row, int col) { return m[col * 4 + row]; }
  float at(int row, int col) const { return m[col * 4 + row]; }
};
inline M4 operator*(const M4& a, const M4& b) {
  M4 r;
  for (int c = 0; c < 4; ++c)
    for (int i = 0; i < 4; ++i) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += a.at(i, k) * b.at(k, c);
      r.at(i, c) = s;
    }
  return r;
}
inline V4 transform(const M4& a, V4 v) {
  auto row = [&](int i) {
    return a.at(i, 0) * v.x + a.at(i, 1) * v.y + a.at(i, 2) * v.z + a.at(i, 3) * v.w;
  };
  return {row(0), row(1), row(2), row(3)};
}
inline V3 point(const M4& a, V3 p) {
  V4 r = transform(a, {p.x, p.y, p.z, 1});
  return {r.x, r.y, r.z};
}
inline V3 direction(const M4& a, V3 d) {
  V4 r = transform(a, {d.x, d.y, d.z, 0});
  return {r.x, r.y, r.z};
}

inline V3 forwardFrom(float yaw, float pitch) {
  return {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
}

// `forward` and `right` must be unit length and perpendicular.
inline M4 viewMatrix(V3 eye, V3 forward, V3 right) {
  V3 f = forward, r = right, u = cross(r, f);
  M4 v;
  V3 axes[3] = {r, u, f};
  for (int i = 0; i < 3; ++i) {
    for (int c = 0; c < 3; ++c) v.at(i, c) = axes[i][c];
    v.at(i, 3) = -dot(axes[i], eye);
  }
  return v;
}

inline M4 projection(float fovY, float aspect, float nearZ, float farZ) {
  float s = 1.0f / std::tan(fovY * 0.5f);
  M4 p;
  p.m.fill(0);
  p.at(0, 0) = s / aspect;
  p.at(1, 1) = s;
  p.at(2, 2) = farZ / (farZ - nearZ);
  p.at(2, 3) = -nearZ * farZ / (farZ - nearZ);
  p.at(3, 2) = 1;
  return p;
}

// Replaces the near plane with a view-space plane (Lengyel, [0,1] depth form).
// Geometry with dot(plane.xyz, p) + plane.w < 0 is clipped. If the eye is almost
// on the plane depth would degenerate, so the ordinary projection is kept.
inline M4 obliqueNear(const M4& proj, V4 plane) {
  if (plane.w > -0.1f) return proj;
  float sx = plane.x < 0 ? -1.0f : 1.0f, sy = plane.y < 0 ? -1.0f : 1.0f;
  float farZ = proj.at(2, 3) / (1.0f - proj.at(2, 2));
  V3 q{sx * farZ / proj.at(0, 0), sy * farZ / proj.at(1, 1), farZ};
  float cq = plane.x * q.x + plane.y * q.y + plane.z * q.z + plane.w;
  if (cq <= 1e-4f) return proj;
  float k = farZ / cq;
  M4 r = proj;
  r.at(2, 0) = plane.x * k;
  r.at(2, 1) = plane.y * k;
  r.at(2, 2) = plane.z * k;
  r.at(2, 3) = plane.w * k;
  return r;
}

// A portal aperture. `right` x `up` = `normal`, which points OUT of the room.
struct PortalFrame {
  V3 center, right, up, normal;
};

// Rigid transform carrying things that leave through `from` into the room of
// `to`. Leaving along +from.normal arrives along -to.normal. Both right and
// normal flip, so this is a rotation; flipping only one would mirror the world.
inline M4 portalTransform(const PortalFrame& from, const PortalFrame& to) {
  M4 t;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      t.at(r, c) = -to.right[r] * from.right[c] + to.up[r] * from.up[c] -
                   to.normal[r] * from.normal[c];
  V3 o = to.center - direction(t, from.center);
  for (int r = 0; r < 3; ++r) t.at(r, 3) = o[r];
  return t;
}

// Undoes a rotation plus translation.
inline M4 rigidInverse(const M4& a) {
  M4 r;
  for (int i = 0; i < 3; ++i)
    for (int k = 0; k < 3; ++k) r.at(i, k) = a.at(k, i);
  V3 o = -direction(r, {a.at(0, 3), a.at(1, 3), a.at(2, 3)});
  for (int i = 0; i < 3; ++i) r.at(i, 3) = o[i];
  return r;
}

// The same opening seen from the other side.
inline PortalFrame reversed(const PortalFrame& f) { return {f.center, -f.right, f.up, -f.normal}; }

// A fixed set of axes for standing in a room: columns are forward at yaw 0,
// left, and up. `up` must point along a world axis.
inline M4 standingFrame(V3 up) {
  V3 forward = std::abs(up.x) > 0.5f ? V3{0, 0, 1} : V3{1, 0, 0}, left = cross(up, forward);
  M4 m;
  for (int i = 0; i < 3; ++i) {
    m.at(i, 0) = forward[i];
    m.at(i, 1) = left[i];
    m.at(i, 2) = up[i];
  }
  return m;
}

// An upright opening whose bottom edge is centred on `foot`.
inline PortalFrame uprightFrame(V3 foot, V3 up, V3 normal, float half) {
  return {foot + up * half, cross(up, normal), up, normal};
}

inline M4 mirrorZ(float z) {
  M4 t;
  t.at(2, 2) = -1;
  t.at(2, 3) = 2 * z;
  return t;
}

}  // namespace prey
