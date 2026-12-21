#include "../engine/core/math.hpp"
#include "check.hpp"
using namespace prey;

static PortalFrame frame(V3 c, V3 right) { return {c, right, {0, 0, 1}, cross(right, {0, 0, 1})}; }
static void near(V3 a, V3 b, int line) {
  if (length(a - b) > 1e-4f) { ++failures; std::cerr << "line " << line << ": got " << a.x << " " << a.y << " " << a.z << "\n"; }
}
#define NEAR(a, b) near(a, b, __LINE__)

int main() {
  // The E3 pair: opposite walls, so the link is a pure translation.
  PortalFrame a = frame({10, 4, 1}, {0, 1, 0}), b = frame({12, 4, 1}, {0, -1, 0});
  M4 ab = portalTransform(a, b);
  NEAR(point(ab, {10, 4.5f, 1.7f}), (V3{12, 4.5f, 1.7f}));
  NEAR(direction(ab, {1, 0, 0}), (V3{1, 0, 0}));

  // A right-angle pair turns the traveller, and the return trip undoes it.
  PortalFrame n = frame({6, 6, 1.5f}, {-1, 0, 0}), w = frame({20, 4, 1.5f}, {0, -1, 0});
  M4 nw = portalTransform(n, w), wn = portalTransform(w, n);
  NEAR(direction(nw, {0, 1, 0}), (V3{1, 0, 0}));
  NEAR(direction(nw, {0, 0, 1}), (V3{0, 0, 1}));
  V3 p{5.3f, 5.1f, 0.4f};
  NEAR(point(wn, point(nw, p)), p);
  // A rotation, not a reflection: handedness is preserved.
  V3 x = direction(nw, {1, 0, 0}), y = direction(nw, {0, 1, 0}), z = direction(nw, {0, 0, 1});
  CHECK_NEAR(dot(cross(x, y), z), 1, 1e-5);

  // [0,1] depth, and right of the viewer lands on the right of the screen.
  M4 proj = projection(1.2f, 1.5f, 0.02f, 200);
  CHECK_NEAR(transform(proj, {0, 0, 0.02f, 1}).z, 0, 1e-5);
  V4 far = transform(proj, {0, 0, 200, 1});
  CHECK_NEAR(far.z / far.w, 1, 1e-5);
  V4 right = transform(proj * viewMatrix({0, 0, 0}, {1, 0, 0}, {0, -1, 0}), {5, -1, 0, 1});
  CHECK(right.x > 0 && right.w > 0);

  // Oblique clipping: zero on the plane, negative behind it, at most w beyond.
  V3 pn = normalize({0.3f, -0.2f, 1});
  V4 plane{pn.x, pn.y, pn.z, -3};
  M4 ob = obliqueNear(proj, plane);
  auto depth = [&](V3 v) { V4 c = transform(ob, {v.x, v.y, v.z, 1}); return c.z / c.w; };
  CHECK_NEAR(depth(pn * 3), 0, 1e-4);
  CHECK(depth(pn * 2.9f) < 0);
  CHECK(depth(pn * 3.1f) > 0);
  CHECK(depth(pn * 50) > depth(pn * 10) && depth(pn * 50) <= 1);
  NEAR(point(mirrorZ(1), {2, 3, 4}), (V3{2, 3, -2}));
  return finish("portal math");
}
