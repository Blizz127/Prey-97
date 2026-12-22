#include "scene.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace prey {
namespace {

constexpr float kCell = 2.0f;       // large faces are split on this grid
constexpr float kAmbient = 0.25f;   // what is left once real bounces do the work
constexpr float kTrimWidth = 0.12f; // glowing rim around portals
constexpr float kMaskDepth = 0.08f; // must exceed the near-plane corner distance

struct Theme {
  V3 wall, floor, ambient, trim;
  Layer wallLayer;
};
Theme themeOf(const std::string& name) {
  if (name == "green") return {{.55f, 1, .7f}, {.6f, .9f, .75f}, {.05f, .10f, .08f}, {.2f, 1, .8f}, kPanel};
  if (name == "amber") return {{1, .75f, .45f}, {1, .7f, .5f}, {.11f, .06f, .04f}, {1, .5f, .1f}, kPanel};
  if (name == "alien") return {{.95f, .6f, .6f}, {.8f, .6f, .65f}, {.10f, .05f, .07f}, {1, .25f, .5f}, kOrganic};
  // Muted, for places lit by a few lamps.
  if (name == "slate") return {{.62f, .66f, .7f}, {.55f, .57f, .6f}, {.045f, .05f, .06f}, {.45f, .55f, .6f}, kPanel};
  if (name == "rust") return {{.72f, .58f, .48f}, {.6f, .52f, .46f}, {.055f, .045f, .04f}, {.7f, .45f, .25f}, kPanel};
  return {{.65f, .8f, 1}, {.7f, .8f, 1}, {.06f, .08f, .13f}, {.3f, .6f, 1}, kPanel};  // blue
}

// Surfaces bounce their own colour: the theme tint times the average texel.
V3 reflectance(V3 tint, Layer layer) {
  static const std::array<float, kLayerCount> mean = [] {
    std::array<float, kLayerCount> m{};
    for (int l = 0; l < kLayerCount; ++l) {
      auto px = buildTexture(l);
      for (size_t i = 0; i < px.size(); i += 4) m[size_t(l)] += float(px[i]) / 255.0f / float(px.size() / 4);
    }
    return m;
  }();
  return tint * mean[layer];
}

void quad(std::vector<Vertex>& out, const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d) {
  for (const Vertex* v : {&a, &b, &c, &a, &c, &d}) out.push_back(*v);
}

std::vector<float> gridLines(float lo, float hi, std::vector<float> extra) {
  int n = std::max(1, int(std::ceil((hi - lo) / kCell - 1e-4f)));
  for (int i = 0; i <= n; ++i) extra.push_back(lo + (hi - lo) * float(i) / float(n));
  std::sort(extra.begin(), extra.end());
  std::vector<float> lines;
  for (float v : extra)
    if (v >= lo - 1e-4f && v <= hi + 1e-4f && (lines.empty() || v - lines.back() > 1e-3f)) lines.push_back(v);
  return lines;
}

// One face of a box, wound counter-clockwise as seen from the +n side.
// It is a side of the sector itself if `shell` is set, and of a breakable wall otherwise.
void face(SceneGeometry& g, bool shell, int sector, const Box& b, int axis, bool maxSide, V3 n, V3 tint, Layer layer,
          V3 trim, const std::vector<const Portal*>& holes) {
  int ua = axis == 0 ? 1 : 0, va = axis == 2 ? 1 : 2;
  std::vector<float> us, vs;
  for (const Portal* p : holes)
    for (float e : {p->half, p->half + kTrimWidth})
      for (float s : {-e, e}) {
        us.push_back(p->frame.center[ua] + s);
        vs.push_back(p->frame.center[va] + s);
      }
  us = gridLines(b.min[ua], b.max[ua], us);
  vs = gridLines(b.min[va], b.max[va], vs);

  LightSurface surface{sector, {}, n, reflectance(tint, layer)};
  for (auto [u, v] : {std::pair{b.min[ua], b.min[va]}, {b.max[ua], b.min[va]}, {b.max[ua], b.max[va]}, {b.min[ua], b.max[va]}}) {
    V3 p;
    p[axis] = maxSide ? b.max[axis] : b.min[axis];
    p[ua] = u;
    p[va] = v;
    surface.polygon.push_back(p);
  }
  int id = shell ? g.lighting.addShell(surface, axis, maxSide) : g.lighting.addOther(surface);

  V3 du, dv;
  du[ua] = 1;
  dv[va] = 1;
  bool flip = dot(cross(du, dv), n) < 0;
  for (size_t i = 0; i + 1 < us.size(); ++i)
    for (size_t j = 0; j + 1 < vs.size(); ++j) {
      float cu = (us[i] + us[i + 1]) / 2, cv = (vs[j] + vs[j + 1]) / 2;
      bool open = false, rim = false;
      for (const Portal* p : holes) {
        float d = std::max(std::abs(cu - p->frame.center[ua]), std::abs(cv - p->frame.center[va]));
        open |= d < p->half;
        rim |= d < p->half + kTrimWidth;
      }
      if (open) continue;
      auto make = [&](float u, float v) {
        V3 p;
        p[axis] = maxSide ? b.max[axis] : b.min[axis];
        p[ua] = u;
        p[va] = v;
        return Vertex{p, {u * 0.5f, -v * 0.5f, float(rim ? kTrim : layer)}, rim ? trim * 0.5f : tint,
                      rim ? Lighting::kFullyLit : g.lighting.uv(id, p)};
      };
      Vertex p00 = make(us[i], vs[j]), p10 = make(us[i + 1], vs[j]);
      Vertex p11 = make(us[i + 1], vs[j + 1]), p01 = make(us[i], vs[j + 1]);
      if (flip) quad(g.vertices, p00, p01, p11, p10);
      else quad(g.vertices, p00, p10, p11, p01);
    }
}

// Cuts along world grid planes on all three axes, so that faces sharing an edge
// split it at the same points and leave no cracks.
void splitOnGrid(const std::vector<V3>& poly, int axis, std::vector<std::vector<V3>>& out) {
  if (axis == 3) {
    out.push_back(poly);
    return;
  }
  float lo = 1e9f, hi = -1e9f;
  for (V3 p : poly) { lo = std::min(lo, p[axis]); hi = std::max(hi, p[axis]); }
  std::vector<V3> rest = poly;
  V3 n;
  n[axis] = 1;
  for (float cut = (std::floor(lo / kCell + 1e-3f) + 1) * kCell; cut < hi - 1e-3f; cut += kCell) {
    auto piece = clipPolygon(rest, n, cut);
    if (!piece.empty()) splitOnGrid(piece, axis + 1, out);
    rest = clipPolygon(rest, -n, -cut);
  }
  if (!rest.empty()) splitOnGrid(rest, axis + 1, out);
}

void brush(SceneGeometry& g, const Map& map, int index) {
  const Brush& b = map.brushes[size_t(index)];
  const Sector& sector = map.sectors[b.sector];
  Theme t = themeOf(sector.theme);
  for (size_t f = 0; f < b.solid.faces.size(); ++f) {
    V3 n = b.solid.faces[f].n;
    std::vector<V3> poly = b.solid.polygons[f];
    for (int i = 0; i < 3 && !poly.empty(); ++i) {
      V3 axis;
      axis[i] = 1;
      poly = clipPolygon(poly, axis, sector.box.max[i]);
      poly = clipPolygon(poly, -axis, -sector.box.min[i]);
    }
    if (poly.size() < 3) continue;
    // Faces lying against the outside of the room can never be seen.
    V3 above = poly[0] + n * 0.01f;
    bool visible = true;
    for (int i = 0; i < 3; ++i)
      if (std::abs(n[i]) > 0.999f) visible = above[i] > sector.box.min[i] && above[i] < sector.box.max[i];
    if (!visible) continue;

    const std::string& m = b.materials[f];
    bool ground = n.z > 0.7f;
    Layer layer = m == "panel" ? kPanel : m == "floor" ? kFloor : m == "ceiling" ? kCeiling : m == "organic" ? kOrganic
                  : m == "crate" ? kCrate : m == "trim" ? kTrim : ground ? kFloor : n.z < -0.7f ? kCeiling : t.wallLayer;
    V3 tint = layer == kCrate ? V3{1, 1, 1} : ground ? t.floor : t.wall;
    int drop = std::abs(n.z) > 0.7f ? 2 : std::abs(n.x) > std::abs(n.y) ? 0 : 1;
    int ua = drop == 0 ? 1 : 0, va = drop == 2 ? 1 : 2;

    int id = g.lighting.addBrushFace({b.sector, poly, n, reflectance(tint, layer)}, index, int(f));
    bool glows = layer == kTrim;
    std::vector<std::vector<V3>> cells;
    splitOnGrid(poly, 0, cells);
    for (const auto& cell : cells) {
      std::vector<Vertex> v;
      for (V3 p : cell)
        v.push_back({p, {p[ua] * 0.5f, -p[va] * 0.5f, float(layer)},
                     glows ? t.trim * 0.5f : tint, glows ? Lighting::kFullyLit : g.lighting.uv(id, p)});
      for (size_t i = 1; i + 1 < v.size(); ++i)
        for (const Vertex* q : {&v[0], &v[i], &v[i + 1]}) g.vertices.push_back(*q);
    }
  }
}

struct Bone { V3 p; float r; };

// Smooth-shaded tube through the bones; local space is forward=+x, up=+z.
void tube(std::vector<Vertex>& out, const Lighting& lighting, int sector, V3 soft, const M4& place, const std::vector<Bone>& bones,
          V3 tint, Layer layer) {
  constexpr int kSides = 8;
  std::vector<std::array<Vertex, kSides + 1>> rings;
  for (size_t i = 0; i < bones.size(); ++i) {
    V3 t = normalize(bones[std::min(i + 1, bones.size() - 1)].p - bones[i ? i - 1 : 0].p);
    V3 side = normalize(cross(std::abs(t.z) > 0.9f ? V3{1, 0, 0} : V3{0, 0, 1}, t)), up = cross(t, side);
    std::array<Vertex, kSides + 1> ring;
    for (int s = 0; s <= kSides; ++s) {
      float a = float(s) / kSides * 6.283185307f;
      V3 n = side * std::cos(a) + up * std::sin(a);
      V3 world = point(place, bones[i].p + n * bones[i].r), wn = direction(place, n);
      ring[s] = {world, {float(s) / kSides * 2, float(i) * 0.3f, float(layer)},
                 mul(soft + lighting.direct(sector, world, wn), tint), Lighting::kFullyLit};
    }
    rings.push_back(ring);
  }
  for (size_t i = 0; i + 1 < rings.size(); ++i)
    for (int s = 0; s < kSides; ++s)
      quad(out, rings[i][s], rings[i][s + 1], rings[i + 1][s + 1], rings[i + 1][s]);
}

float hash(int x, int y, int seed) {
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(seed) * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return float((h ^ (h >> 16)) & 0xffff) / 65535.0f;
}
// Tileable value noise; `cells` must divide the texture size.
float noise(float x, float y, int cells, int seed) {
  float fx = x / kTextureSize * float(cells), fy = y / kTextureSize * float(cells);
  int ix = int(std::floor(fx)), iy = int(std::floor(fy));
  float u = fx - float(ix), v = fy - float(iy);
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) { return hash((a + cells) % cells, (b + cells) % cells, seed); };
  return (h(ix, iy) * (1 - u) + h(ix + 1, iy) * u) * (1 - v) + (h(ix, iy + 1) * (1 - u) + h(ix + 1, iy + 1) * u) * v;
}

}  // namespace

// A shallow open box sunk behind the aperture. Its silhouette is exactly the
// aperture, but it survives the near plane while the eye crosses the portal.
void appendPortalMask(std::vector<Vertex>& out, const PortalFrame& f, float half) {
  // The back is a touch smaller, so the box floor wins over a room floor it rests on.
  auto at = [&](float r, float u, float n) {
    float h = half - n * std::min(0.006f, half * 0.1f);
    return Vertex{f.center + f.right * (r * h) + f.up * (u * h) + f.normal * (n * kMaskDepth), {}, {}, {}};
  };
  const float ring[5][2] = {{1, -1}, {-1, -1}, {-1, 1}, {1, 1}, {1, -1}};
  quad(out, at(1, -1, 1), at(-1, -1, 1), at(-1, 1, 1), at(1, 1, 1));
  for (int i = 0; i < 4; ++i) {
    const float *a = ring[i], *b = ring[i + 1];
    quad(out, at(a[0], a[1], 0), at(b[0], b[1], 0), at(b[0], b[1], 1), at(a[0], a[1], 1));
  }
}

void appendRim(std::vector<Vertex>& out, const PortalFrame& f, float half) {
  const V3 glow{.75f, .45f, 1};
  const float width = std::min(kTrimWidth, half * 0.3f), thick = 0.03f;
  auto at = [&](float r, float u, float n, float s) {
    return Vertex{f.center + f.right * r + f.up * u + f.normal * n, {s * 0.5f, n * 4, kTrim}, glow * 0.5f, Lighting::kFullyLit};
  };
  const float corner[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
  for (int i = 0; i < 4; ++i) {
    const float *a = corner[i], *b = corner[i + 1];
    float in = half + 0.004f, wide = half + width, s = half * 2;  // just under the floor, not level with it
    // Seen along +normal, against it, from inside the opening and from outside.
    quad(out, at(a[0] * in, a[1] * in, thick, 0), at(b[0] * in, b[1] * in, thick, s), at(b[0] * wide, b[1] * wide, thick, s), at(a[0] * wide, a[1] * wide, thick, 0));
    std::swap(out[out.size() - 5], out[out.size() - 4]);
    std::swap(out[out.size() - 2], out[out.size() - 1]);
    quad(out, at(a[0] * in, a[1] * in, -thick, 0), at(b[0] * in, b[1] * in, -thick, s), at(b[0] * wide, b[1] * wide, -thick, s), at(a[0] * wide, a[1] * wide, -thick, 0));
    quad(out, at(a[0] * in, a[1] * in, -thick, 0), at(a[0] * in, a[1] * in, thick, 0), at(b[0] * in, b[1] * in, thick, s), at(b[0] * in, b[1] * in, -thick, s));
    quad(out, at(a[0] * wide, a[1] * wide, -thick, 0), at(b[0] * wide, b[1] * wide, -thick, s), at(b[0] * wide, b[1] * wide, thick, s), at(a[0] * wide, a[1] * wide, thick, 0));
  }
}

void appendMine(std::vector<Vertex>& out, V3 p, V3 up, bool armed, float t) {
  M4 stand = standingFrame(up);
  V3 x = direction(stand, {1, 0, 0}), y = direction(stand, {0, 1, 0});
  float pulse = armed ? 0.6f + 0.4f * std::sin(t * 9) : 0.25f;
  auto at = [&](float radius, float angle, float high, V3 color) {
    return Vertex{p + x * (std::cos(angle) * radius) + y * (std::sin(angle) * radius) + up * high,
                  {radius * 4, angle, float(high > 0.05f ? kTrim : kPanel)}, color, Lighting::kFullyLit};
  };
  const V3 shell{.16f, .16f, .2f}, lamp = V3{.75f, .45f, 1} * (0.5f * pulse);
  for (int i = 0; i < 8; ++i) {
    float a = float(i) * 0.785398163f, b = a + 0.785398163f;
    quad(out, at(.14f, a, 0, shell), at(.14f, b, 0, shell), at(.11f, b, .05f, shell), at(.11f, a, .05f, shell));
    for (const Vertex& v : {at(0, 0, .07f, lamp), at(.11f, a, .051f, lamp), at(.11f, b, .051f, lamp)}) out.push_back(v);
  }
}

void appendSpark(std::vector<Vertex>& out, V3 c, float radius, V3 color) {
  const V3 tips[6] = {{1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  auto at = [&](int i) { return Vertex{c + tips[i] * radius, {0, 0, kTrim}, color * 0.6f, Lighting::kFullyLit}; };
  for (int i = 0; i < 4; ++i) {
    int j = (i + 1) % 4;
    for (int k : {i, j, 4, j, i, 5}) out.push_back(at(k));
  }
}

// Modelled after the real single-action revolver that the design document names, not after
// any 1997 artwork: none of the gun itself was found. Gun space: forward +x, left +y, up +z,
// with the origin where the barrel meets the cylinder.
void appendRevolver(std::vector<Vertex>& out, const Lighting& lighting, const HeldGun& g) {
  V3 up = cross(g.right, g.forward);
  auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  float kick = g.sinceShot < 0.03f ? g.sinceShot / 0.03f : std::exp(-(g.sinceShot - 0.03f) * 9);
  float down = g.reload < 0 ? 0 : smooth(g.reload * 5) * smooth((1 - g.reload) * 5);  // lowered and tipped to load
  float swing = g.bob * 4.2f;
  V3 at = g.eye + g.forward * (0.36f - 0.05f * kick - 0.04f * down) +
          g.right * (0.115f - 0.05f * down + std::sin(swing) * 0.006f * g.stride) -
          up * (0.105f + 0.03f * down - 0.012f * kick + std::abs(std::cos(swing)) * 0.007f * g.stride);
  // Barrel up when it kicks, turned a little towards the middle of the view.
  float rise = 0.45f * kick + 0.75f * down, turn = 0.05f + 0.35f * down;
  V3 x = normalize(g.forward * std::cos(rise) + up * std::sin(rise) - g.right * turn), y = normalize(cross(up * std::cos(rise) - g.forward * std::sin(rise), x)), z = cross(x, y);
  M4 place;
  V3 axes[3] = {x, y, z};
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) place.at(i, k) = axes[k][i];
    place.at(i, 3) = at[i];
  }
  V3 soft = lighting.ambient(g.sector) + lighting.bouncedBelow(g.sector, g.eye, direction(standingFrame(g.up), {0, 0, -1}));
  soft = soft * 0.8f + V3{.12f, .12f, .12f};  // never quite lost in the dark
  if (g.sinceShot < 0.06f) soft = soft + V3{.3f, .24f, .13f} * (1 - g.sinceShot / 0.06f);
  const V3 steel{.5f, .52f, .58f}, dark{.3f, .31f, .35f}, wood{.55f, .3f, .16f}, skin{.75f, .5f, .36f}, cloth{.32f, .27f, .22f};
  auto part = [&](std::vector<Bone> bones, V3 tint, Layer layer = kSkin) { tube(out, lighting, g.sector, soft, place, bones, tint, layer); };

  part({{{0, 0, 0}, .0095f}, {{.135f, 0, 0}, .0085f}, {{.1351f, 0, 0}, .0045f}, {{.12f, 0, 0}, .0045f}}, steel);  // barrel and muzzle
  part({{{.128f, 0, .009f}, .001f}, {{.129f, 0, .016f}, .0022f}, {{.118f, 0, .009f}, .001f}}, steel);              // front sight
  part({{{.004f, -.009f, -.0105f}, .001f}, {{.006f, -.009f, -.0105f}, .0052f}, {{.095f, -.009f, -.0105f}, .0052f}, {{.1f, -.009f, -.0105f}, .001f}}, dark);  // ejector rod
  // Cylinder: a drum with six flutes, turning one chamber a shot.
  const V3 axle{0, 0, -.0125f};
  part({{axle + V3{-.043f, 0, 0}, .001f}, {axle + V3{-.0429f, 0, 0}, .0205f}, {axle + V3{-.004f, 0, 0}, .0205f}, {axle + V3{-.002f, 0, 0}, .018f}, {axle + V3{-.0019f, 0, 0}, .001f}}, steel);
  float settle = std::min(g.sinceShot / 0.18f, 1.0f) - 1;
  for (int i = 0; i < 6; ++i) {
    float a = (float(i + g.turned) + smooth(settle + 1) - 1) * 1.04719755f;
    V3 rim{0, std::sin(a) * .0195f, std::cos(a) * .0195f};
    part({{axle + rim + V3{-.028f, 0, 0}, .0005f}, {axle + rim + V3{-.024f, 0, 0}, .0035f}, {axle + rim + V3{-.0015f, 0, 0}, .0045f}, {axle + rim + V3{-.0014f, 0, 0}, .0005f}}, dark * 0.6f);
  }
  // Frame: top strap, recoil shield, and the strap under the cylinder.
  part({{{.004f, 0, .0105f}, .0035f}, {{-.02f, 0, .0115f}, .004f}, {{-.046f, 0, .011f}, .0045f}, {{-.054f, 0, .004f}, .006f}}, dark);
  part({{{-.044f, 0, -.012f}, .0235f}, {{-.05f, 0, -.013f}, .0215f}, {{-.058f, 0, -.017f}, .012f}, {{-.063f, 0, -.02f}, .004f}}, dark);
  part({{{.004f, 0, -.022f}, .0045f}, {{-.002f, 0, -.034f}, .0055f}, {{-.03f, 0, -.036f}, .0055f}, {{-.056f, 0, -.032f}, .007f}}, dark);
  // Hammer: back after each shot until it is cocked again.
  float cocked = g.reload >= 0 ? 0 : smooth((g.sinceShot - 0.1f) * 6);
  V3 spur{-.062f - .012f * cocked, 0, .013f - .008f * cocked};
  part({{{-.052f, 0, -.006f}, .0045f}, {spur, .0035f}, {spur + V3{-.012f, 0, .003f}, .0022f}}, steel);
  // Trigger and guard.
  part({{{-.032f, 0, -.038f}, .0018f}, {{-.031f, 0, -.05f}, .0016f}, {{-.026f, 0, -.056f}, .001f}}, steel);
  part({{{-.012f, 0, -.038f}, .0022f}, {{-.014f, 0, -.056f}, .0022f}, {{-.026f, 0, -.064f}, .0022f}, {{-.04f, 0, -.058f}, .0022f}, {{-.046f, 0, -.042f}, .0022f}}, steel);
  // Grip.
  part({{{-.054f, 0, -.02f}, .009f}, {{-.062f, 0, -.04f}, .0125f}, {{-.071f, 0, -.066f}, .013f}, {{-.085f, 0, -.09f}, .0155f}, {{-.09f, 0, -.1f}, .012f}, {{-.092f, 0, -.103f}, .001f}}, wood, kCrate);
  // A hand around it: palm, three fingers, trigger finger, thumb, and the sleeve.
  part({{{-.078f, -.012f, -.036f}, .012f}, {{-.088f, -.014f, -.06f}, .019f}, {{-.1f, -.012f, -.082f}, .02f}, {{-.135f, -.016f, -.1f}, .023f}, {{-.17f, -.022f, -.115f}, .024f}}, skin);
  for (int i = 0; i < 3; ++i) {
    float low = -.056f - .017f * float(i), back = -.006f * float(i);
    part({{{-.082f + back, -.022f, low}, .008f}, {{-.058f + back, -.021f, low}, .0085f}, {{-.047f + back, -.004f, low}, .0085f}, {{-.052f + back, .013f, low}, .0082f}, {{-.068f + back, .019f, low}, .0065f}}, skin);
  }
  part({{{-.078f, -.02f, -.04f}, .0085f}, {{-.052f, -.017f, -.044f}, .0078f}, {{-.034f, -.007f, -.05f}, .007f}, {{-.028f, .002f, -.051f}, .005f}}, skin);
  part({{{-.08f, .002f, -.03f}, .009f}, {{-.068f, .015f, -.022f}, .0085f}, {{-.05f, .017f, -.018f}, .0065f}}, skin);
  part({{{-.158f, -.02f, -.109f}, .026f}, {{-.165f, -.021f, -.112f}, .033f}, {{-.25f, -.035f, -.15f}, .042f}, {{-.42f, -.06f, -.23f}, .05f}}, cloth, kOrganic);

  if (g.sinceShot < 0.05f) appendSpark(out, point(place, {.165f, 0, 0}), 0.022f * (1 - 0.6f * g.sinceShot / 0.05f), {1.6f, 1.1f, .5f});
}

// Original stand-in figures, not the 1997 characters.
void appendFigure(std::vector<Vertex>& out, const Lighting& lighting, const Figure& f) {
  M4 place = f.place;
  V3 up = direction(place, {0, 0, 1});
  if (f.fallen > 0) {  // topples backwards around the heels
    float a = f.fallen * f.fallen * 1.5f;
    M4 tilt;
    tilt.at(0, 0) = tilt.at(2, 2) = std::cos(a);
    tilt.at(0, 2) = -std::sin(a);
    tilt.at(2, 0) = std::sin(a);
    tilt.at(2, 3) = 0.12f * f.fallen;
    place = place * tilt;
  }
  V3 soft = lighting.ambient(f.sector) + lighting.bouncedBelow(f.sector, point(f.place, {0, 0, 1}), -up);
  soft = soft + V3{.9f, .25f, .15f} * f.flash;
  const V3 coat = f.guard ? V3{.62f, .3f, .22f} : V3{.55f, .6f, .75f}, skin = f.guard ? V3{.75f, .8f, .6f} : V3{.95f, .7f, .55f};
  const V3 cloth = f.guard ? V3{.3f, .32f, .3f} : V3{.35f, .33f, .4f}, metal{.45f, .47f, .5f};
  auto limb = [&](std::vector<Bone> bones, V3 tint, Layer layer = kSkin) { tube(out, lighting, f.sector, soft, place, bones, tint, layer); };
  limb({{{0, 0, .86f}, .03f}, {{0, 0, .9f}, .15f}, {{0, 0, 1.12f}, .15f}, {{0, 0, 1.36f}, .19f}, {{0, 0, 1.47f}, .1f}, {{0, 0, 1.5f}, .05f}}, coat);
  limb({{{0, 0, 1.48f}, .05f}, {{.01f, 0, 1.56f}, .07f}, {{.02f, 0, 1.65f}, .1f}, {{.01f, 0, 1.74f}, .085f}, {{0, 0, 1.79f}, .02f}}, skin);
  if (f.guard) {
    limb({{{0, 0, 1.64f}, .115f}, {{0, 0, 1.7f}, .125f}, {{0, 0, 1.78f}, .09f}, {{0, 0, 1.83f}, .01f}}, metal, kPanel);
    for (float side : {-1.0f, 1.0f}) limb({{{0, side * .14f, 1.42f}, .03f}, {{0, side * .22f, 1.45f}, .1f}, {{0, side * .3f, 1.4f}, .03f}}, metal, kPanel);
    limb({{{.3f, -.13f, 1.25f}, .02f}, {{.34f, -.13f, 1.25f}, .05f}, {{.62f, -.13f, 1.27f}, .035f}, {{.66f, -.13f, 1.27f}, .01f}}, metal, kPanel);
  }
  float phase = f.walked * 4.2f;
  for (float side : {-1.0f, 1.0f}) {
    float swing = std::sin(phase) * side * 0.26f * f.stride, lift = std::max(0.0f, std::cos(phase) * side) * 0.1f * f.stride;
    V3 hip{0, side * .09f, .9f}, foot{swing, side * .1f, .05f + lift};
    V3 knee = (hip + foot) * 0.5f + V3{.05f + lift, 0, 0};
    limb({{hip, .095f}, {knee, .065f}, {foot, .05f}, {foot + V3{.05f, 0, -.02f}, .045f}, {foot + V3{.16f, 0, -.03f}, .02f}}, cloth);
    // The right arm holds something up in front, the left one swings.
    V3 shoulder{0, side * .2f, 1.42f};
    V3 hand = side < 0 ? V3{.42f, -.12f, 1.22f} : V3{.05f + swing * .7f, .27f, .88f};
    V3 elbow = side < 0 ? V3{.12f, -.27f, 1.12f} : V3{-.04f + swing * .3f, .27f, 1.14f};
    limb({{shoulder, .07f}, {elbow, .05f}, {hand, .038f}, {hand + (hand - elbow) * .2f, .015f}}, coat);
  }
  if (f.charge >= 0) appendSpark(out, point(place, {.72f, -.13f, 1.27f}), 0.04f + 0.1f * f.charge, V3{.4f, 1, .5f} * (0.5f + f.charge));
}

SceneGeometry buildScene(const Map& map, LightOptions options) {
  std::vector<V3> ambient;
  for (const Sector& s : map.sectors) ambient.push_back(themeOf(s.theme).ambient * kAmbient);
  if (map.prototype) ambient[size_t(map.prototypeSector)] = {.02f, .02f, .02f};
  SceneGeometry g{Lighting(map, ambient, options), {}, {}, {}, {}, {}, {}};
  auto record = [&](auto&& emit) {
    Range r{uint32_t(g.vertices.size()), 0};
    emit();
    r.count = uint32_t(g.vertices.size()) - r.first;
    return r;
  };
  auto holesIn = [&](int s, int axis, bool maxSide) {
    std::vector<const Portal*> holes;
    for (const Portal& p : map.portals)
      if (p.from == s && p.axis == axis && p.maxSide == maxSide) holes.push_back(&p);
    return holes;
  };
  auto floorOf = [&](int s) {
    Theme t = themeOf(map.sectors[s].theme);
    face(g, true, s, map.sectors[s].box, 2, false, {0, 0, 1}, t.floor, kFloor, t.trim, holesIn(s, 2, false));
  };
  for (int s = 0; s < int(map.sectors.size()); ++s) {
    const Sector& sector = map.sectors[s];
    Theme t = themeOf(sector.theme);
    bool mirrored = std::any_of(map.mirrors.begin(), map.mirrors.end(), [&](auto& m) { return m.sector == s; });
    g.rooms.push_back(record([&] {
      if (s == map.prototypeSector) {
        for (const auto& v : map.prototype->vertices) g.vertices.push_back({v.position, v.uvLayer, {v.lightColumns, v.lightRows, 0}, {v.lightX, v.lightY}});
        return;
      }
      for (int axis = 0; axis < 2; ++axis)
        for (bool maxSide : {false, true}) {
          V3 n;
          n[axis] = maxSide ? -1.0f : 1.0f;
          face(g, true, s, sector.box, axis, maxSide, n, t.wall, t.wallLayer, t.trim, holesIn(s, axis, maxSide));
        }
      face(g, true, s, sector.box, 2, true, {0, 0, -1}, t.wall, kCeiling, t.trim, holesIn(s, 2, true));
      if (!mirrored) floorOf(s);
      for (size_t b = 0; b < map.brushes.size(); ++b)
        if (map.brushes[b].sector == s) brush(g, map, int(b));
    }));
  }
  for (const MirrorFloor& m : map.mirrors) g.mirrorFloors.push_back(record([&] { floorOf(m.sector); }));
  for (const DestructibleWall& w : map.walls)
    g.walls.push_back(record([&] {
      for (int axis = 0; axis < 3; ++axis)
        for (bool maxSide : {false, true}) {
          V3 n;
          n[axis] = maxSide ? 1.0f : -1.0f;
          face(g, false, w.sector, w.box, axis, maxSide, n, {1, 1, 1}, kCrate, {}, {});
        }
    }));
  for (const Portal& p : map.portals) g.portalMasks.push_back(record([&] { appendPortalMask(g.vertices, p.frame, p.half); }));
  g.fullscreen = record([&] {
    for (V3 p : {V3{-1, -1, 1}, V3{3, -1, 1}, V3{-1, 3, 1}}) g.vertices.push_back({p, {}, {}, {}});
  });
  g.lighting.bake();
  return g;
}

void appendCreature(std::vector<Vertex>& out, const Lighting& lighting, const CreatureSpawn& c, float t) {
  // Patrol a circle. Leg phase follows distance walked so the feet do not skate.
  float r = std::max(c.patrolRadius, 0.01f), walked = t * 0.9f, around = walked / r;
  V3 p = c.position + V3{std::cos(around) * r, std::sin(around) * r, 0};
  float yaw = around + 1.5707963f;
  M4 place;
  place.at(0, 0) = std::cos(yaw); place.at(0, 1) = -std::sin(yaw);
  place.at(1, 0) = std::sin(yaw); place.at(1, 1) = std::cos(yaw);
  place.at(0, 3) = p.x; place.at(1, 3) = p.y; place.at(2, 3) = p.z;

  float stride = walked * 5.0f, bob = std::sin(stride * 2) * 0.03f;
  V3 soft = lighting.ambient(c.sector) + lighting.bouncedBelow(c.sector, p + V3{0, 0, 0.5f});
  const V3 hide{.95f, .85f, .7f}, dark{.55f, .45f, .45f};

  std::vector<Bone> spine;
  const float height[] = {.62f, .72f, .86f, .92f, .88f, .98f, 1.18f, 1.22f, 1.12f};
  const float girth[] = {.02f, .07f, .16f, .21f, .22f, .13f, .13f, .15f, .03f};
  for (int i = 0; i < 9; ++i) {
    float sway = std::sin(stride - float(i) * 0.6f) * 0.05f * float(std::abs(i - 4)) / 4;
    spine.push_back({{-0.95f + float(i) * 0.2f, sway, height[i] + bob}, girth[i]});
  }
  tube(out, lighting, c.sector, soft, place, spine, hide, kSkin);

  for (int leg = 0; leg < 4; ++leg) {
    float side = leg & 1 ? 1.0f : -1.0f, x = leg & 2 ? 0.02f : -0.5f;
    float phase = stride + ((leg == 0 || leg == 3) ? 0 : 3.14159265f);
    float swing = std::sin(phase) * 0.18f, lift = std::max(0.0f, std::cos(phase)) * 0.12f;
    V3 hip{x, side * .15f, .88f + bob}, foot{x + swing + .05f, side * .3f, .04f + lift};
    V3 knee = (hip + foot) * 0.5f + V3{-.12f, side * .12f, .1f};
    tube(out, lighting, c.sector, soft, place, {{hip, .1f}, {knee, .06f}, {foot, .035f}, {foot + V3{.12f, 0, -.02f}, .015f}}, dark, kSkin);
  }
  for (float side : {-1.0f, 1.0f}) {
    float wave = std::sin(t * 3 + side) * 0.08f;
    tube(out, lighting, c.sector, soft, place,
         {{{.5f, side * .06f, 1.28f + bob}, .035f},
          {{.62f, side * .18f, 1.48f + bob}, .022f},
          {{.86f, side * .2f + wave, 1.5f + bob + wave}, .005f}}, dark, kSkin);
  }
}

std::vector<uint8_t> buildTexture(int layer) {
  std::vector<uint8_t> px(size_t(kTextureSize * kTextureSize * 4));
  for (int y = 0; y < kTextureSize; ++y)
    for (int x = 0; x < kTextureSize; ++x) {
      float fx = float(x), fy = float(y);
      float grain = hash(x, y, layer) * 0.08f, cloud = noise(fx, fy, 4, layer) * 0.18f + noise(fx, fy, 16, layer + 9) * 0.1f;
      auto seam = [](int v, int period) { int m = v % period; return m == 0 ? -0.3f : m == 1 ? 0.14f : 0.0f; };
      float v = 0.5f;
      switch (layer) {
        case kPanel: {
          int col = x % 32, row = y % 32;
          bool rivet = (col == 5 || col == 27) && (row == 5 || row == 27);
          v = .5f + cloud + grain + seam(x, 32) + seam(y, 32) + (rivet ? .25f : 0) - (y % 32 > 26 ? .06f : 0);
          break;
        }
        case kFloor: {
          bool tread = ((x + y) % 16 < 3 && (x / 8 + y / 8) % 2) || ((x - y + 64) % 16 < 3 && !((x / 8 + y / 8) % 2));
          v = .42f + cloud + grain + (tread ? .14f : 0) + seam(x, 64) + seam(y, 64);
          break;
        }
        case kCeiling: v = .36f + cloud + grain + seam(x, 16) * .6f + seam(y, 64); break;
        case kOrganic: {
          float n = noise(fx, fy, 4, 31) + noise(fx, fy, 8, 32) * .5f;
          float vein = 1 - std::min(1.0f, std::abs(n - .75f) * 9);
          v = .34f + noise(fx, fy, 8, 33) * .3f + vein * .3f + grain;
          break;
        }
        case kCrate: {
          int edge = std::min({x, y, 63 - x, 63 - y});
          bool brace = std::abs(x - y) < 4 || std::abs(x + y - 63) < 4;
          v = .45f + cloud + grain + (edge < 6 || brace ? .16f : 0) - (edge == 6 ? .25f : 0);
          break;
        }
        case kTrim: v = .8f + ((x + y) % 16 < 8 ? .15f : 0); break;
        case kSkin: v = .45f + noise(fx, fy, 8, 51) * .35f + (noise(fx, fy, 16, 52) > .62f ? -.18f : 0) + grain; break;
      }
      uint8_t c = uint8_t(std::clamp(v, 0.0f, 1.0f) * 255);
      size_t i = size_t(y * kTextureSize + x) * 4;
      px[i] = px[i + 1] = px[i + 2] = c;
      px[i + 3] = 255;
    }
  return px;
}

}  // namespace prey
