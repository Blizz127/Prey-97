#include "scene.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "model.hpp"
#include "picture.hpp"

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

Layer stockLayer(const std::string& m) {
  static const std::pair<const char*, Layer> names[] = {
      {"panel", kPanel}, {"floor", kFloor}, {"ceiling", kCeiling}, {"organic", kOrganic}, {"crate", kCrate}, {"trim", kTrim}, {"plaster", kPlaster},
      {"planks", kPlanks}, {"tiles", kTiles}, {"dirt", kDirt}, {"rug", kRug}, {"rock", kRock}, {"stone", kStone}, {"wood", kWood}, {"leather", kLeather},
      {"metal", kMetal}, {"cloth", kCloth}, {"checker", kChecker}, {"corrugated", kCorrugated}, {"hazard", kHazard}};
  for (const auto& [name, layer] : names)
    if (m == name) return layer;
  return kPanel;
}

// Which way a picture lies on a face: upright, and readable from the front.
struct Lay { V3 right, up; };
Lay layOn(V3 n) {
  if (std::abs(n.z) > .7f) return {{1, 0, 0}, {0, 1, 0}};
  return {normalize(cross({0, 0, 1}, n)), normalize(V3{0, 0, 1} - n * n.z)};
}

// The texture coordinates of p on a face with these corners.
V3 pictureAt(const Look& look, V3 n, const std::vector<V3>& face, V3 p) {
  Lay lay = layOn(n);
  float u = dot(p, lay.right) * look.u, v = -dot(p, lay.up) * look.v;
  if (look.u == 0 || look.v == 0) {
    float u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
    for (V3 c : face) {
      u0 = std::min(u0, dot(c, lay.right)); u1 = std::max(u1, dot(c, lay.right));
      v0 = std::min(v0, dot(c, lay.up)); v1 = std::max(v1, dot(c, lay.up));
    }
    // A hair inside the edges, where the far side of the picture would shine through.
    if (look.u == 0) u = .004f + .992f * (dot(p, lay.right) - u0) / std::max(u1 - u0, 1e-4f);
    if (look.v == 0) v = .996f - .992f * (dot(p, lay.up) - v0) / std::max(v1 - v0, 1e-4f);
  }
  return {u, v, float(look.layer)};
}

Look plainLook(Layer layer, V3 tint) { return {layer, tint, reflectance(tint, layer), .5f, .5f}; }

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
void face(SceneGeometry& g, bool shell, int sector, const Box& b, int axis, bool maxSide, V3 n, const Look& look,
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

  LightSurface surface{sector, {}, n, look.reflect, {}};
  for (auto [u, v] : {std::pair{b.min[ua], b.min[va]}, {b.max[ua], b.min[va]}, {b.max[ua], b.max[va]}, {b.min[ua], b.max[va]}}) {
    V3 p;
    p[axis] = maxSide ? b.max[axis] : b.min[axis];
    p[ua] = u;
    p[va] = v;
    surface.polygon.push_back(p);
  }
  const int id = shell ? g.lighting.addShell(surface, axis, maxSide) : g.lighting.addOther(surface);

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
        rim |= !p->plain && d < p->half + kTrimWidth;
      }
      if (open) continue;
      auto make = [&](float u, float v) {
        V3 p;
        p[axis] = maxSide ? b.max[axis] : b.min[axis];
        p[ua] = u;
        p[va] = v;
        return Vertex{p, rim ? V3{u * 0.5f, -v * 0.5f, float(kTrim)} : pictureAt(look, n, surface.polygon, p), rim ? trim * 0.5f : look.tint,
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
    if (m == "none") continue;
    bool ground = n.z > 0.7f;
    int own = map.findMaterial(m);
    Look look;
    if (own >= 0) look = g.looks[size_t(own)];
    else {
      Layer layer = m == "auto" ? (ground ? kFloor : n.z < -0.7f ? kCeiling : t.wallLayer) : stockLayer(m);
      look = plainLook(layer, layer == kCrate ? V3{1, 1, 1} : ground ? t.floor : t.wall);
    }
    int drop = std::abs(n.z) > 0.7f ? 2 : std::abs(n.x) > std::abs(n.y) ? 0 : 1;
    int ua = drop == 0 ? 1 : 0, va = drop == 2 ? 1 : 2;

    int id = g.lighting.addBrushFace({b.sector, poly, n, look.reflect, {}}, index, int(f));
    bool glows = look.layer == kTrim;
    std::vector<std::vector<V3>> cells;
    splitOnGrid(poly, 0, cells);
    for (const auto& cell : cells) {
      std::vector<Vertex> v;
      for (V3 p : cell)
        v.push_back({p, own < 0 ? V3{p[ua] * 0.5f, -p[va] * 0.5f, float(look.layer)} : pictureAt(look, n, b.solid.polygons[f], p),
                     glows ? t.trim * 0.5f : look.tint, glows ? Lighting::kFullyLit : g.lighting.uv(id, p)});
      for (size_t i = 1; i + 1 < v.size(); ++i)
        for (const Vertex* q : {&v[0], &v[i], &v[i + 1]}) g.vertices.push_back(*q);
    }
  }
}

// A tube of light in a dark holder.
void strip(SceneGeometry& g, const Strip& s) {
  V3 x = normalize(s.to - s.from), z = s.out, y = cross(z, x), middle = (s.from + s.to) * 0.5f;
  float along = length(s.to - s.from) / 2, across = s.width / 2;
  float peak = std::max({s.color.x, s.color.y, s.color.z, 1e-3f});
  V3 glow = (s.color * (.7f / peak) + V3{.3f, .3f, .3f}) * .56f;
  auto box = [&](float a, float b, float deep, V3 color, Layer layer) {
    auto at = [&](float i, float j, float k) {
      return Vertex{middle + x * (i * a) + y * (j * b) + z * (k * deep), {(i + 1) * a * 2, j * .5f + .5f, float(layer)}, color, Lighting::kFullyLit};
    };
    quad(g.vertices, at(-1, -1, 1), at(1, -1, 1), at(1, 1, 1), at(-1, 1, 1));
    quad(g.vertices, at(-1, -1, 0), at(1, -1, 0), at(1, -1, 1), at(-1, -1, 1));
    quad(g.vertices, at(1, 1, 0), at(-1, 1, 0), at(-1, 1, 1), at(1, 1, 1));
    quad(g.vertices, at(1, -1, 0), at(1, 1, 0), at(1, 1, 1), at(1, -1, 1));
    quad(g.vertices, at(-1, 1, 0), at(-1, -1, 0), at(-1, -1, 1), at(-1, 1, 1));
  };
  box(along + .05f, across + .05f, .05f, V3{.12f, .12f, .13f} + s.color * (.08f / peak), kPanel);
  box(along, across, .075f, glow, kGlow);
}

// Polygons of the 1995 map in the manner of 1998: smooth textures, and light maps that start
// from the light of 1995, blended between its blocks, and add lamps, sky and bounces.
struct Skin {
  V3 average;
  float u{1}, v{1};  // pictures per tile of 1995
};
void relitPolygon(SceneGeometry& g, const Map& map, size_t index, const std::vector<Skin>& skins, int firstLayer) {
  const Prototype95& proto = *map.prototype;
  const Prototype95::Polygon& poly = proto.polygons[index];
  const Prototype95::Vertex* fan = &proto.vertices[size_t(poly.first)];
  const Prototype95::Vertex* largest = fan;
  float best = 0;
  LightSurface surface{map.prototypeSector, {fan[0].position, fan[1].position}, {}, {}, {}};
  for (int i = 0; i < poly.count; i += 3) {
    V3 n = cross(fan[i + 1].position - fan[i].position, fan[i + 2].position - fan[i].position);
    if (length(n) > best) { best = length(n); largest = fan + i; surface.normal = normalize(n); }
    surface.polygon.push_back(fan[i + 2].position);
  }
  int texture = int(fan->uvLayer.z + .5f), id = -1;
  if (best > 1e-6f) {
    V3 a = largest[0].position, ab = largest[1].position - a, ac = largest[2].position - a, n = cross(ab, ac);
    V3 ua = largest[0].uvLayer, ub = largest[1].uvLayer - ua, uc = largest[2].uvLayer - ua;
    float over = 1 / dot(n, n);
    int x0 = int(fan->lightX), y0 = int(fan->lightY), columns = int(fan->lightColumns), rows = int(fan->lightRows);
    V3 tint = map.tint;
    surface.start = [=, &proto](V3 p) {
      V3 d = p - a;
      V3 uv = ua + ub * (dot(cross(d, ac), n) * over) + uc * (dot(cross(ab, d), n) * over);
      float x = std::clamp(uv.x / 16 - .5f, 0.0f, float(columns - 1)), y = std::clamp(uv.y / 16 - .5f, 0.0f, float(rows - 1));
      int ix = int(x), iy = int(y);
      auto row = [&](int i, int j) {
        i = x0 + std::min(i, columns - 1);
        j = y0 + std::min(j, rows - 1);
        return float(proto.light[size_t(j * Prototype95::kLightWidth + i) * 4]) / 32;  // 16 of 31 leaves colours alone
      };
      float fx = x - float(ix), fy = y - float(iy);
      float b = (row(ix, iy) * (1 - fx) + row(ix + 1, iy) * fx) * (1 - fy) + (row(ix, iy + 1) * (1 - fx) + row(ix + 1, iy + 1) * fx) * fy;
      return tint * b;
    };
    surface.reflect = skins[size_t(texture)].average;
    id = g.lighting.addSkin(std::move(surface));
  }
  for (int i = 0; i < poly.count; ++i)
    g.vertices.push_back({fan[i].position, {fan[i].uvLayer.x / 64 * skins[size_t(texture)].u, fan[i].uvLayer.y / 64 * skins[size_t(texture)].v, float(firstLayer + texture)}, {1, 1, 1},
                          id < 0 ? Lighting::kFullyLit : g.lighting.uv(id, fan[i].position)});
}

// The 1995 map has a few polygons that lie exactly on others, which then flicker through each
// other. Leaves out those that a larger one covers completely.
std::vector<bool> coveredPolygons(const Prototype95& proto) {
  struct Flat { std::vector<V3> corners; V3 normal; float d{}, area{}; };
  std::vector<Flat> flats;
  auto areaOf = [](const std::vector<V3>& c) {
    V3 sum;
    for (size_t k = 1; k + 1 < c.size(); ++k) sum = sum + cross(c[k] - c[0], c[k + 1] - c[0]);
    return length(sum) / 2;
  };
  for (const auto& poly : proto.polygons) {
    const Prototype95::Vertex* fan = &proto.vertices[size_t(poly.first)];
    Flat f;
    f.corners = {fan[0].position, fan[1].position};
    V3 sum;
    for (int i = 0; i < poly.count; i += 3) {
      f.corners.push_back(fan[i + 2].position);
      sum = sum + cross(fan[i + 1].position - fan[i].position, fan[i + 2].position - fan[i].position);
    }
    f.normal = normalize(sum);
    f.d = dot(f.normal, f.corners[0]);
    f.area = areaOf(f.corners);
    flats.push_back(std::move(f));
  }
  std::vector<bool> covered(flats.size());
  for (size_t i = 0; i < flats.size(); ++i)
    for (size_t j = 0; j < flats.size() && !covered[i]; ++j) {
      const Flat &small = flats[i], &large = flats[j];
      if (i == j || covered[j] || small.area < 1e-4f || large.area < small.area - 1e-4f) continue;
      if (dot(small.normal, large.normal) < 0.9999f || std::abs(small.d - large.d) > 0.004f) continue;
      std::vector<V3> shared = small.corners;
      for (size_t k = 0; k < large.corners.size() && !shared.empty(); ++k) {
        V3 a = large.corners[k], outward = normalize(cross(large.corners[(k + 1) % large.corners.size()] - a, large.normal));
        if (length(outward) > 0.5f) shared = clipPolygon(shared, outward, dot(outward, a));
      }
      covered[i] = shared.size() > 2 && areaOf(shared) > small.area * 0.995f;
    }
  return covered;
}

bool polishedBy(const Map& map, const MirrorFloor& m, const Prototype95::Polygon& poly) {
  const Prototype95::Vertex* fan = &map.prototype->vertices[size_t(poly.first)];
  V3 middle;
  for (int i = 0; i < poly.count; ++i) {
    if (std::abs(fan[i].position.z - m.area.min.z) > 0.03f) return false;
    middle = middle + fan[i].position * (1 / float(poly.count));
  }
  return cross(fan[1].position - fan[0].position, fan[2].position - fan[0].position).z > 0 &&
         middle.x > m.area.min.x && middle.x < m.area.max.x && middle.y > m.area.min.y && middle.y < m.area.max.y;
}

struct Bone { V3 p; float r; };

// Smooth-shaded tube through the bones; local space is forward=+x, up=+z.
using Glows = std::vector<Lighting::Glow>;
void tube(std::vector<Vertex>& out, const Glows& glows, V3 soft, const M4& place, const std::vector<Bone>& bones,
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
                 mul(soft + Lighting::shine(glows, world, wn), tint), Lighting::kFullyLit};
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
constexpr int kDrawn = 64;  // textures are drawn this large, then enlarged

// Tileable value noise; `cells` must divide the size.
float noise(float x, float y, int cells, int seed) {
  float fx = x / kDrawn * float(cells), fy = y / kDrawn * float(cells);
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
void appendPortalMask(std::vector<Vertex>& out, const PortalFrame& f, float half, bool round) {
  // The back is a touch smaller, so the box floor wins over a room floor it rests on.
  auto at = [&](float r, float u, float n) {
    float h = half - n * std::min(0.006f, half * 0.1f);
    return Vertex{f.center + f.right * (r * h) + f.up * (u * h) + f.normal * (n * kMaskDepth), {}, {}, {}};
  };
  if (round) {
    constexpr int kSides = 24;
    for (int i = 0; i < kSides; ++i) {
      float a = -float(i) / kSides * 6.283185307f, b = -float(i + 1) / kSides * 6.283185307f;
      float ax = std::cos(a), ay = std::sin(a), bx = std::cos(b), by = std::sin(b);
      for (const Vertex& v : {at(0, 0, 1), at(ax, ay, 1), at(bx, by, 1)}) out.push_back(v);
      quad(out, at(ax, ay, 0), at(bx, by, 0), at(bx, by, 1), at(ax, ay, 1));
    }
    return;
  }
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

// The portal of the 1998 show: a round opening, held by one ring, with two more tumbling around it.
void appendRings(std::vector<Vertex>& out, const Lighting& lighting, int sector, const PortalFrame& f, float half, float t) {
  const Glows glows = lighting.probe(sector, f.center + f.normal * 0.3f);
  V3 soft = lighting.ambient(sector) + lighting.bouncedBelow(sector, f.center) + V3{.1f, .1f, .1f};
  const V3 tints[3] = {{.52f, .36f, .24f}, {.36f, .32f, .5f}, {.48f, .27f, .29f}};
  for (int ring = 0; ring < 3; ++ring) {
    float a = ring == 0 ? 0 : t * (ring == 1 ? .7f : -.5f) + float(ring), c = std::cos(a), s = std::sin(a);
    V3 x = f.right, y = f.up, z = f.normal;
    if (ring == 1) { y = f.up * c + f.normal * s; z = f.normal * c - f.up * s; }
    if (ring == 2) { x = f.right * c + f.normal * s; z = f.normal * c - f.right * s; }
    M4 place;
    V3 axes[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) {
      for (int k = 0; k < 3; ++k) place.at(i, k) = axes[k][i];
      place.at(i, 3) = f.center[i];
    }
    // A flat band, with a lit bead along both of its edges.
    float in = half * (1 + .16f * float(ring)) + .004f, wide = .11f, deep = .09f;
    constexpr int kSides = 24;  // as many as the opening has
    auto at = [&](int i, float r, float d, V3 n) {
      float angle = float(i) / kSides * 6.283185307f;
      V3 out98{std::cos(angle), std::sin(angle), 0}, p = out98 * r + V3{0, 0, d}, normal = out98 * n.x + V3{0, 0, n.z};
      return Vertex{point(place, p), {float(i) * .4f, (r - in) * 4 + d * 4, float(kPanel)},
                    mul(soft + Lighting::shine(glows, point(place, p), direction(place, normal)), tints[ring]), Lighting::kFullyLit};
    };
    for (int i = 0; i < kSides; ++i) {
      int j = i + 1;
      const V3 up{0, 0, 1}, down{0, 0, -1}, inner{-1, 0, 0}, outer{1, 0, 0};
      quad(out, at(i, in, deep, up), at(i, in + wide, deep, up), at(j, in + wide, deep, up), at(j, in, deep, up));
      quad(out, at(j, in, -deep, down), at(j, in + wide, -deep, down), at(i, in + wide, -deep, down), at(i, in, -deep, down));
      quad(out, at(i, in, -deep, inner), at(i, in, deep, inner), at(j, in, deep, inner), at(j, in, -deep, inner));
      quad(out, at(j, in + wide, -deep, outer), at(j, in + wide, deep, outer), at(i, in + wide, deep, outer), at(i, in + wide, -deep, outer));
    }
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

M4 gunPlace(const HeldGun& g) {
  V3 up = cross(g.right, g.forward);
  auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  float kick = g.sinceShot < 0.03f ? g.sinceShot / 0.03f : std::exp(-(g.sinceShot - 0.03f) * (g.blaster ? 16 : 9));
  float down = g.reload < 0 ? 0 : smooth(g.reload * 5) * smooth((1 - g.reload) * 5);  // lowered and tipped to load
  float away = 1 - smooth(g.raised), swing = g.bob * 4.2f;
  if (g.melee) {  // drawn back, then across from the right, then back to rest
    float t = g.sinceShot / .42f, hit = t < 1 ? std::sin(std::min(t * 1.9f, 1.0f) * 3.14159f) * (t < .53f ? 1 : 0) : 0;
    float across = t < 1 ? smooth(t * 2.4f) * smooth((1 - t) * 1.8f) : 0;
    V3 at = g.eye + g.forward * (.40f + .12f * hit) + g.right * (.20f - .30f * across + std::sin(swing) * .020f * g.stride) - up * (.24f - .08f * across + std::abs(std::cos(swing)) * .014f * g.stride + .35f * away);
    V3 z = normalize(up * (1 - .75f * across) + g.forward * (.25f + 1.1f * across) - g.right * (.12f + .55f * across)), y = normalize(cross(z, g.forward + g.right * .3f)), x = cross(y, z);
    M4 tool;
    V3 frame[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) {
      for (int k = 0; k < 3; ++k) tool.at(i, k) = frame[k][i];
      tool.at(i, 3) = at[i];
    }
    return tool;
  }
  const float hip = 1 - g.aim;  // raised, the gun lies under the middle of the view and hardly sways
  V3 at = g.eye + g.forward * ((g.blaster ? 0.38f : 0.36f) + (g.blaster ? 0.02f : 0.10f) * g.aim - (g.blaster ? 0.035f : 0.05f) * kick - 0.04f * down) +
          g.right * (((g.blaster ? 0.125f : 0.115f) * hip - (g.blaster ? 0.019f : 0.0f) * g.aim) - 0.05f * down + std::sin(swing) * 0.015f * g.stride * (0.25f + 0.75f * hip)) -
          up * ((g.blaster ? 0.215f : 0.105f) - (g.blaster ? 0.078f : 0.081f) * g.aim + 0.03f * down - 0.012f * kick + std::abs(std::cos(swing)) * 0.010f * g.stride + 0.28f * away);
  // Barrel up when it kicks, turned a little towards the middle of the view.
  float rise = (g.blaster ? 0.07f : 0.45f - 0.2f * g.aim) * kick + 0.75f * down - 0.7f * away, turn = 0.05f * hip + 0.35f * down + (g.blaster ? 0.02f * hip + 0.015f * kick * g.side : 0);
  V3 x = normalize(g.forward * std::cos(rise) + up * std::sin(rise) - g.right * turn), y = normalize(cross(up * std::cos(rise) - g.forward * std::sin(rise), x)), z = cross(x, y);
  M4 place;
  V3 axes[3] = {x, y, z};
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) place.at(i, k) = axes[k][i];
    place.at(i, 3) = at[i];
  }
  return place;
}

GunLight gunLight(const Lighting& lighting, const HeldGun& g) {
  GunLight l{lighting.probe(g.sector, g.eye), lighting.ambient(g.sector) + lighting.bouncedBelow(g.sector, g.eye, direction(standingFrame(g.up), {0, 0, -1}))};
  l.soft = l.soft * 0.8f + V3{.15f, .15f, .15f};  // never quite lost in the dark
  for (auto& glow : l.glows) glow.color = glow.color * 0.6f;  // so close to the eye, full light would dazzle
  // One faint light of its own over the left shoulder, so that its shape always shows.
  l.glows.push_back({g.eye + g.up * 0.7f - g.right * 0.6f - g.forward * 0.1f, V3{.5f, .49f, .48f} + l.soft * 0.4f, 4});
  if (g.sinceShot < 0.06f) l.soft = l.soft + (g.blaster ? V3{.08f, .22f, .26f} : V3{.3f, .24f, .13f}) * (1 - g.sinceShot / 0.06f);
  return l;
}

// Modelled after the real single-action revolver that the design document names, not after
// any 1997 artwork: none of the gun itself was found. The origin is where the barrel meets
// the cylinder.
void appendRevolver(std::vector<Vertex>& out, const HeldGun& g, const M4& place, const GunLight& light) {
  auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  const Glows& glows = light.glows;
  const V3 soft = light.soft;
  const V3 steel{.5f, .52f, .58f}, dark{.3f, .31f, .35f}, wood{.42f, .24f, .14f};
  auto part = [&](std::vector<Bone> bones, V3 tint, Layer layer = kMetal) { tube(out, glows, soft, place, bones, tint, layer); };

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
  part({{{-.054f, 0, -.02f}, .009f}, {{-.062f, 0, -.04f}, .0125f}, {{-.071f, 0, -.066f}, .013f}, {{-.085f, 0, -.09f}, .0155f}, {{-.09f, 0, -.1f}, .012f}, {{-.092f, 0, -.103f}, .001f}}, wood, kLeather);
  if (g.sinceShot < 0.05f && !g.softFlash) appendSpark(out, point(place, {.165f, 0, 0}), 0.022f * (1 - 0.6f * g.sinceShot / 0.05f), {1.6f, 1.1f, .5f});
}

SceneGeometry buildScene(const Map& map, LightOptions options) {
  std::vector<V3> ambient;
  for (const Sector& s : map.sectors) ambient.push_back(themeOf(s.theme).ambient * kAmbient);
  if (map.prototype) ambient[size_t(map.prototypeSector)] = {.02f, .02f, .02f};
  SceneGeometry g{Lighting(map, ambient, options), {}, {}, {}, {}, {}, {}, {}, {}, {}, {}};
  for (int i = 0; i < kLayerCount; ++i) {
    g.textures.push_back(buildTexture(i));
    setGloss(g.textures.back(), glossOf(i));
  }
  std::vector<Skin> skins;  // of the 1995 textures
  if (map.relit)
    for (size_t i = 0; i < map.prototype->textures.size(); ++i) {
      Skin skin;
      std::vector<uint8_t> picture;
      for (const Reskin& r : map.reskins)
        if (r.texture == map.prototype->names[i] && !map.pictures.empty()) {
          picture = resizeTile(loadPicture(map.pictures + "/" + r.file), kTextureSize, r.gain);
          skin.u = 1 / r.wide;
          skin.v = 1 / r.high;
        }
      if (picture.empty()) {
        std::vector<uint8_t> rgba;
        for (uint8_t index : map.prototype->textures[i][0])
          for (size_t k = 0; k < 4; ++k) rgba.push_back(map.prototype->colors[(16 * 256 + size_t(index)) * 4 + k]);
        picture = enlarge(rgba, .8f, int(i) + 100);
      }
      for (size_t k = 0; k < picture.size(); ++k)
        if (k % 4 < 3) skin.average[int(k % 4)] += float(picture[k]) / 255 / float(kTextureSize * kTextureSize);
      setGloss(picture, .3f);
      skins.push_back(skin);
      g.textures.push_back(std::move(picture));
    }
  auto average = [](const std::vector<uint8_t>& picture) {
    V3 sum;
    for (size_t k = 0; k < picture.size(); ++k)
      if (k % 4 < 3) sum[int(k % 4)] += float(picture[k]) / 255 / float(kTextureSize * kTextureSize);
    return sum;
  };
  for (const Material& m : map.materials) {
    Look look = plainLook(stockLayer(m.standIn), m.tint);
    if (m.file != "-" && !map.pictures.empty()) {
      std::vector<uint8_t> picture = resizeTile(loadPicture(map.pictures + "/" + m.file), kTextureSize, m.gain);
      setGloss(picture, glossOf(stockLayer(m.standIn)));
      look = {int(g.textures.size()), {1, 1, 1}, average(picture), 0, 0};
      g.textures.push_back(std::move(picture));
    }
    look.u = m.wide > 0 ? 1 / m.wide : 0;
    look.v = m.high > 0 ? 1 / m.high : 0;
    g.looks.push_back(look);
  }
  auto lookOf = [&](const std::string& name, const Look& otherwise) {
    if (name.empty() || name == "auto") return otherwise;
    int own = map.findMaterial(name);
    return own >= 0 ? g.looks[size_t(own)] : plainLook(stockLayer(name), {1, 1, 1});
  };
  const std::vector<bool> covered = map.relit ? coveredPolygons(*map.prototype) : std::vector<bool>{};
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
    if (map.sectors[size_t(s)].floor == "none") return;
    face(g, true, s, map.sectors[s].box, 2, false, {0, 0, 1}, lookOf(map.sectors[size_t(s)].floor, plainLook(kFloor, t.floor)), t.trim, holesIn(s, 2, false));
  };
  for (int s = 0; s < int(map.sectors.size()); ++s) {
    const Sector& sector = map.sectors[s];
    Theme t = themeOf(sector.theme);
    bool mirrored = std::any_of(map.mirrors.begin(), map.mirrors.end(), [&](auto& m) { return m.whole && m.sector == s; });
    g.rooms.push_back(record([&] {
      for (const Strip& lamp : map.strips)
        if (lamp.sector == s) strip(g, lamp);
      if (s == map.prototypeSector && map.relit) {
        for (size_t i = 0; i < map.prototype->polygons.size(); ++i)
          if (!covered[i] && std::none_of(map.mirrors.begin(), map.mirrors.end(), [&](auto& m) { return !m.whole && polishedBy(map, m, map.prototype->polygons[i]); }))
            relitPolygon(g, map, i, skins, kLayerCount);
        return;
      }
      if (s == map.prototypeSector) {
        for (const auto& v : map.prototype->vertices) g.vertices.push_back({v.position, v.uvLayer, {v.lightColumns, v.lightRows, 0}, {v.lightX, v.lightY}});
        return;
      }
      const bool outside = s == map.sky.sector;  // no walls, and the sky for a ceiling
      for (int axis = 0; axis < 2 && !outside && sector.wall != "none"; ++axis)
        for (bool maxSide : {false, true}) {
          V3 n;
          n[axis] = maxSide ? -1.0f : 1.0f;
          face(g, true, s, sector.box, axis, maxSide, n, lookOf(sector.wall, plainLook(t.wallLayer, t.wall)), t.trim, holesIn(s, axis, maxSide));
        }
      if (!outside && sector.ceiling != "none") face(g, true, s, sector.box, 2, true, {0, 0, -1}, lookOf(sector.ceiling, plainLook(kCeiling, t.wall)), t.trim, holesIn(s, 2, true));
      if (!mirrored) floorOf(s);
      for (size_t b = 0; b < map.brushes.size(); ++b)
        if (map.brushes[b].sector == s) brush(g, map, int(b));
    }));
  }
  for (const MirrorFloor& m : map.mirrors) g.mirrorFloors.push_back(record([&] {
      if (m.whole) return floorOf(m.sector);
      for (size_t i = 0; map.relit && i < map.prototype->polygons.size(); ++i)
        if (!covered[i] && polishedBy(map, m, map.prototype->polygons[i])) relitPolygon(g, map, i, skins, kLayerCount);
    }));
  for (const DestructibleWall& w : map.walls)
    g.walls.push_back(record([&] {
      if (w.material == "none") return;
      for (int axis = 0; axis < 3; ++axis)
        for (bool maxSide : {false, true}) {
          V3 n;
          n[axis] = maxSide ? 1.0f : -1.0f;
          face(g, false, w.sector, w.box, axis, maxSide, n, lookOf(w.sides[size_t(axis * 2 + maxSide)].empty() ? w.material : w.sides[size_t(axis * 2 + maxSide)], plainLook(kCrate, {1, 1, 1})), {}, {});
        }
    }));
  for (const Portal& p : map.portals) g.portalMasks.push_back(record([&] { appendPortalMask(g.vertices, p.frame, p.half); }));
  g.fullscreen = record([&] {
    for (V3 p : {V3{-1, -1, 1}, V3{3, -1, 1}, V3{-1, 3, 1}}) g.vertices.push_back({p, {}, {}, {}});
  });
  for (const DestructibleWall& w : map.walls) g.looks.push_back(lookOf(w.pieces.empty() ? w.material : w.pieces, plainLook(kCrate, {1, 1, 1})));
  for (const Door& d : map.doors) g.looks.push_back(lookOf(d.material, plainLook(kWood, {1, 1, 1})));
  g.lighting.bake();
  // Furniture stands still, so its light is worked out once.
  std::vector<std::pair<std::string, Model>> models;
  for (const Prop& p : map.props) {
    auto known = std::find_if(models.begin(), models.end(), [&](const auto& m) { return m.first == p.model; });
    if (known == models.end()) {
      models.push_back({p.model, loadModel(map.models + "/" + p.model + ".p98model", [&](const std::string& name) -> const Look* {
                          int own = map.findMaterial(name);
                          return own < 0 ? nullptr : &g.looks[size_t(own)];
                        })});
      known = models.end() - 1;
    }
    Bones bones;
    M4& place = bones[kRoot];
    place.at(0, 0) = place.at(1, 1) = std::cos(p.yaw);
    place.at(1, 0) = std::sin(p.yaw);
    place.at(0, 1) = -place.at(1, 0);
    for (int i = 0; i < 3; ++i) place.at(i, 3) = p.foot[i];
    // Seen from just above it, or below for things that hang: what stands in its place would hide the lamps.
    V3 middle = point(place, known->second.lightFrom());
    Shine shine{g.lighting.probe(p.sector, middle), g.lighting.ambient(p.sector) + g.lighting.bouncedBelow(p.sector, middle), middle + V3{0, 0, .6f}};
    g.props.push_back(record([&] { appendModel(g.vertices, known->second, bones, shine); }));
  }
  return g;
}

void appendBox(std::vector<Vertex>& out, const Box& b, const M4& place, const Look& look, const std::vector<Lighting::Glow>& glows, V3 soft) {
  for (int axis = 0; axis < 3; ++axis)
    for (bool maxSide : {false, true}) {
      V3 n, c[4];
      n[axis] = maxSide ? 1.0f : -1.0f;
      int ua = axis == 0 ? 1 : 0, va = axis == 2 ? 1 : 2;
      std::vector<V3> face;
      for (int i = 0; i < 4; ++i) {
        c[i][axis] = maxSide ? b.max[axis] : b.min[axis];
        c[i][ua] = i == 1 || i == 2 ? b.max[ua] : b.min[ua];
        c[i][va] = i > 1 ? b.max[va] : b.min[va];
        face.push_back(c[i]);
      }
      if (dot(cross(c[1] - c[0], c[2] - c[0]), n) < 0) std::swap(c[1], c[3]);
      V3 wn = direction(place, n);
      Vertex v[4];
      for (int i = 0; i < 4; ++i) {
        V3 p = point(place, c[i]);
        v[i] = {p, pictureAt(look, n, face, c[i]), mul(soft * (.85f + .15f * wn.z) + Lighting::shine(glows, p, wn), look.tint), Lighting::kFullyLit};
      }
      quad(out, v[0], v[1], v[2], v[3]);
    }
}

void appendDecal(std::vector<Vertex>& out, const Decal& d, V3 light) {
  const V3 colors[] = {{.42f, .015f, .01f}, {.05f, .045f, .04f}, {.045f, .035f, .03f}};
  // Later ones lie on top of earlier ones.
  V3 lift = d.normal * (.004f + .0004f * float(d.id % 16));
  V3 tint = mul(light + V3{.03f, .03f, .03f}, colors[d.kind]) * (d.kind == Decal::kBlood ? 1.5f : 1.0f);
  auto at = [&](V3 p, float dark) { return Vertex{p + lift, {dot(p, V3{1, .3f, 0}) * 2, dot(p, V3{0, .3f, 1}) * 2, float(kPlaster)}, tint * dark, Lighting::kFullyLit}; };
  for (size_t i = 0; i < d.rim.size(); ++i)
    for (const Vertex& v : {at(d.center, .75f), at(d.rim[i], 1), at(d.rim[(i + 1) % d.rim.size()], 1)}) out.push_back(v);
}

void appendGlow(std::vector<Vertex>& out, V3 center, float radius, V3 color, V3 eye, float turn) {
  V3 n = normalize(eye - center);
  if (length(n) < .5f) n = {0, 0, 1};
  V3 x = normalize(cross(std::abs(n.z) > .9f ? V3{1, 0, 0} : V3{0, 0, 1}, n)), y = cross(n, x);
  float c = std::cos(turn) * radius, s = std::sin(turn) * radius;
  V3 u = x * c + y * s, v = y * c - x * s;
  auto at = [&](float a, float b) { return Vertex{center + u * a + v * b, {a * .5f + .5f, b * .5f + .5f, float(kFire)}, color * .5f, Lighting::kFullyLit}; };
  quad(out, at(-1, -1), at(1, -1), at(1, 1), at(-1, 1));
}

void appendCorona(std::vector<Vertex>& out, V3 at, float radius, V3 color, V3 eye) {
  V3 to = eye - at;
  float far = length(to);
  if (far < .3f) return;
  // Moved towards the eye, and made smaller by as much, so that it looks the same.
  float nearer = std::min(radius * 1.2f, far * .5f);
  appendGlow(out, at + to * (nearer / far), radius * (1 - nearer / far), color, eye, .6f);
}

float glossOf(int layer) {
  switch (layer) {
    case kMetal: return 1;
    case kArmor: case kChina: return .9f;
    case kCorrugated: case kTiles: return .8f;
    case kPanel: case kTrim: case kChecker: case kHazard: return .65f;
    case kFloor: case kCeiling: return .5f;
    case kWood: case kLeather: case kFlesh: return .3f;
    case kPlanks: case kOrganic: return .18f;
    default: return 0;
  }
}

void setGloss(std::vector<uint8_t>& rgba, float gloss) {
  for (size_t k = 3; k < rgba.size(); k += 4) rgba[k] = uint8_t(std::clamp(gloss, 0.0f, 1.0f) * 255);
}

void appendShadow(std::vector<Vertex>& out, Range of, V3 foot, V3 up, V3 from) {
  V3 d = foot + up * .9f - from;  // the way the light goes
  float fall = -dot(d, up);
  V3 flat = d + up * fall;
  float slant = length(flat) / std::max(fall, .05f);
  if (slant > 1.3f) flat = flat * (1.3f / slant);  // never longer than that
  const V3 slide = flat * (1 / std::max(fall, .05f));
  for (uint32_t i = 0; i < of.count; ++i) {
    Vertex v = out[of.first + i];
    float high = std::max(dot(v.position - foot, up), 0.0f);
    v.position = v.position + slide * high - up * (dot(v.position - foot, up) - .014f);
    v.color = {0, 0, 0};
    v.light = Lighting::kFullyLit;
    out.push_back(v);
  }
}

void appendFlames(std::vector<Vertex>& out, V3 foot, V3 up, float size, V3 eye, float t) {
  M4 stand = standingFrame(up);
  for (int i = 0; i < 24; ++i) {
    float offset = hash(i, int(foot.x * 7 + foot.y * 13), 95), life = t * (.75f + .3f * hash(i, 1, 96)) + offset, a = life - std::floor(life);
    float around = hash(i, int(std::floor(life)), 97) * 6.283f, off = std::sqrt(hash(i, int(std::floor(life)), 98)) * size * .42f * (1 - .7f * a);
    V3 at = foot + direction(stand, {std::cos(around) * off, std::sin(around) * off, 0}) + up * (size * (.06f + 1.35f * a));
    float heat = 1 - a;
    appendGlow(out, at, size * (.34f * std::sqrt(heat) + .06f), V3{1.6f, .38f + .8f * heat * heat, .05f + .4f * heat * heat * heat} * (std::min(a * 8, 1.0f) * heat * .9f), eye, around + a);
  }
}

void appendBeam(std::vector<Vertex>& out, V3 foot, V3 up, float t, float whole, V3 eye) {
  const V3 green{.16f, .62f, .34f};
  float strong = std::min({t * 2.5f, (whole - t) * 3, 1.0f});
  if (strong <= 0) return;
  for (int i = 0; i < 34; ++i)  // a column that is lost in the clouds
    appendGlow(out, foot + up * (.1f + .42f * float(i)), .95f, green * (.17f * strong * (1 - float(i) / 40)), eye, float(i));
  for (int i = 0; i < 26; ++i) {  // dust that rises in it
    float life = t * .8f + hash(i, 3, 41), a = life - std::floor(life), around = hash(i, 5, 42) * 6.283f + t;
    V3 x = direction(standingFrame(up), {std::cos(around), std::sin(around), 0});
    appendGlow(out, foot + x * (.75f * std::sqrt(hash(i, 7, 43))) + up * (a * 4.5f), .05f, V3{.7f, 1.5f, .95f} * (strong * (1 - a)), eye, around);
  }
}

float textWidth(const std::string& text, float high, float aspect) { return float(text.size()) * high * (6 / 7.0f) / aspect; }
void appendText(std::vector<Vertex>& out, const std::string& text, float left, float top, float high, float aspect, V3 color) {
  // A letter's field is 12 dots high and 8 wide, its own 7 and 5. Letters stand 6 apart.
  float dot = high / 7, x = left;
  for (char ch : text) {
    int letter = ch >= 32 && ch < 127 ? ch - 32 : 31;
    float u = float(letter % 16) * 16 / kTextureSize, v = float(letter / 16) * 24 / kTextureSize;
    float x0 = x - dot / aspect, x1 = x0 + 8 * dot / aspect, y1 = top + 2 * dot, y0 = y1 - 12 * dot;
    auto at = [&](float px, float py, float pu, float pv) { return Vertex{{px, py, 0}, {u + pu * 16 / kTextureSize, v + pv * 24 / kTextureSize, float(kFont)}, color * .5f, Lighting::kFullyLit}; };
    if (ch != ' ') quad(out, at(x0, y0, 0, 1), at(x1, y0, 1, 1), at(x1, y1, 1, 0), at(x0, y1, 0, 0));
    x += 6 * dot / aspect;
  }
}

// After an explosion in a screenshot of E3 1997: balls of fire inside a flat, white-edged ring.
void appendBlast(std::vector<Vertex>& out, const Blast& b, V3 up, V3 eye, float t) {
  auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return 1 - (1 - x) * (1 - x) * (1 - x); };
  M4 stand = standingFrame(up);
  float ring = t / .55f;
  if (ring < 1) {
    float size = b.radius * .95f * ease(ring), glow = std::pow(1 - ring, .8f) * .5f;
    V3 x = direction(stand, {1, 0, 0}) * size, y = direction(stand, {0, 1, 0}) * size;
    auto at = [&](float a, float c) { return Vertex{b.position + x * a + y * c, {a * .5f + .5f, c * .5f + .5f, float(kShock)}, V3{1, .86f, .62f} * glow, Lighting::kFullyLit}; };
    quad(out, at(-1, -1), at(1, -1), at(1, 1), at(-1, 1));
  }
  uint32_t seed = uint32_t(b.at * 977) * 31u + 5u;
  auto random = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 16) / 65536.0f; };
  for (int i = 0; i < 16; ++i) {
    V3 way{random() * 2 - 1, random() * 2 - 1, random() * 1.3f - .3f};
    float late = random() * .16f, life = .55f + random() * .6f, size = b.radius * (.16f + .16f * random()), turn = random() * 6.28f, a = (t - late) / life;
    if (a <= 0 || a >= 1) continue;
    float heat = 1 - a;
    V3 color = V3{1.7f, .44f + 1.0f * heat * heat, .05f + .75f * heat * heat * heat} * (std::min(a * 12, 1.0f) * std::sqrt(heat));
    appendGlow(out, b.position + direction(stand, way) * (b.radius * .52f * ease(a * 1.2f)) + up * (b.radius * .12f * a), size * (.55f + .75f * ease(a)), color, eye, turn + a);
  }
  if (t < .1f) appendGlow(out, b.position, b.radius * .7f, V3{2.4f, 1.9f, 1.2f} * (1 - t / .1f), eye);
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
  const Glows glows = lighting.probe(c.sector, p + V3{0, 0, 1});
  V3 soft = lighting.ambient(c.sector) + lighting.bouncedBelow(c.sector, p + V3{0, 0, 0.5f});
  const V3 hide{.95f, .85f, .7f}, dark{.55f, .45f, .45f};

  std::vector<Bone> spine;
  const float height[] = {.62f, .72f, .86f, .92f, .88f, .98f, 1.18f, 1.22f, 1.12f};
  const float girth[] = {.02f, .07f, .16f, .21f, .22f, .13f, .13f, .15f, .03f};
  for (int i = 0; i < 9; ++i) {
    float sway = std::sin(stride - float(i) * 0.6f) * 0.05f * float(std::abs(i - 4)) / 4;
    spine.push_back({{-0.95f + float(i) * 0.2f, sway, height[i] + bob}, girth[i]});
  }
  tube(out, glows, soft, place, spine, hide, kSkin);

  for (int leg = 0; leg < 4; ++leg) {
    float side = leg & 1 ? 1.0f : -1.0f, x = leg & 2 ? 0.02f : -0.5f;
    float phase = stride + ((leg == 0 || leg == 3) ? 0 : 3.14159265f);
    float swing = std::sin(phase) * 0.18f, lift = std::max(0.0f, std::cos(phase)) * 0.12f;
    V3 hip{x, side * .15f, .88f + bob}, foot{x + swing + .05f, side * .3f, .04f + lift};
    V3 knee = (hip + foot) * 0.5f + V3{-.12f, side * .12f, .1f};
    tube(out, glows, soft, place, {{hip, .1f}, {knee, .06f}, {foot, .035f}, {foot + V3{.12f, 0, -.02f}, .015f}}, dark, kSkin);
  }
  for (float side : {-1.0f, 1.0f}) {
    float wave = std::sin(t * 3 + side) * 0.08f;
    tube(out, glows, soft, place,
         {{{.5f, side * .06f, 1.28f + bob}, .035f},
          {{.62f, side * .18f, 1.48f + bob}, .022f},
          {{.86f, side * .2f + wave, 1.5f + bob + wave}, .005f}}, dark, kSkin);
  }
}

std::vector<uint8_t> enlarge(const std::vector<uint8_t>& rgba, float relief, int seed) {
  constexpr int kFrom = 64, kTo = kTextureSize, kTimes = kTo / kFrom;
  auto grey = [](V3 c) { return c.x * .3f + c.y * .59f + c.z * .11f; };
  std::vector<V3> small(kFrom * kFrom), calm(small.size()), big(size_t(kTo) * kTo);
  for (size_t i = 0; i < small.size(); ++i) small[i] = V3{float(rgba[i * 4]), float(rgba[i * 4 + 1]), float(rgba[i * 4 + 2])} * (1 / 255.0f);
  // Few colours make for speckles. Even out neighbours that nearly match, but keep edges.
  for (int y = 0; y < kFrom; ++y)
    for (int x = 0; x < kFrom; ++x) {
      V3 here = small[size_t(y * kFrom + x)], sum;
      float total = 0;
      for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
          V3 c = small[size_t(((y + j) & (kFrom - 1)) * kFrom + ((x + i) & (kFrom - 1)))];
          float d = length(c - here), w = std::exp(-d * d * 180) / (1 + float(i * i + j * j) * .5f);
          sum = sum + c * w;
          total += w;
        }
      calm[size_t(y * kFrom + x)] = sum * (1 / total);
    }
  auto cubic = [](float t) {  // Catmull-Rom, which stays crisp
    t = std::abs(t);
    return t < 1 ? (1.5f * t - 2.5f) * t * t + 1 : t < 2 ? ((-.5f * t + 2.5f) * t - 4) * t + 2 : 0.0f;
  };
  for (int y = 0; y < kTo; ++y)
    for (int x = 0; x < kTo; ++x) {
      float fx = (float(x) + .5f) / kTimes - .5f, fy = (float(y) + .5f) / kTimes - .5f;
      int ix = int(std::floor(fx)), iy = int(std::floor(fy));
      V3 sum;
      for (int j = -1; j <= 2; ++j)
        for (int i = -1; i <= 2; ++i)
          sum = sum + calm[size_t(((iy + j) & (kFrom - 1)) * kFrom + ((ix + i) & (kFrom - 1)))] *
                          (cubic(fx - float(ix + i)) * cubic(fy - float(iy + j)));
      big[size_t(y * kTo + x)] = sum;
    }
  auto at = [&](int x, int y) { return big[size_t((y & (kTo - 1)) * kTo + (x & (kTo - 1)))]; };
  std::vector<uint8_t> out(size_t(kTo) * kTo * 4);
  for (int y = 0; y < kTo; ++y)
    for (int x = 0; x < kTo; ++x) {
      V3 c = at(x, y), around = (at(x - 3, y) + at(x + 3, y) + at(x, y - 3) + at(x, y + 3)) * .25f;
      c = c + (c - around) * .7f;
      // Bright parts stand out: lit from above, shaded below.
      float lean = std::clamp((grey(at(x + 1, y + 2)) - grey(at(x - 1, y - 2))) * relief, -.35f, .35f);
      float sx = float(x) / kTimes, sy = float(y) / kTimes;
      float wear = (hash(x, y, seed) - .5f) * .10f + (noise(sx, sy, 64, seed + 1) - .5f) * .16f + (noise(sx, sy, 32, seed + 2) - .5f) * .12f;
      c = c * (1 + lean + wear);
      size_t k = size_t(y * kTo + x) * 4;
      for (int i = 0; i < 3; ++i) out[k + size_t(i)] = uint8_t(std::clamp(c[i], 0.0f, 1.0f) * 255 + .5f);
      out[k + 3] = 255;
    }
  return out;
}

// Five columns of seven dots for each character from the space on, the lowest bit at the top.
const char* const kLetters =
    "000000000000005F00000007000700147F147F14242A7F2A12231308646236495522500005030000"
    "001C2241000041221C0014083E081408083E08080050300000080808080800606000002010080402"
    "3E5149453E00427F400042615149462141454B311814127F1027454545393C4A4949300171090503"
    "3649494936064949291E003636000000563600000814224100141414141400412214080201510906"
    "324979413E7E1111117E7F494949363E414141227F4141221C7F494949417F090909013E4149497A"
    "7F0808087F00417F41002040413F017F081422417F404040407F020C027F7F0408107F3E4141413E"
    "7F090909063E4151215E7F09192946464949493101017F01013F4040403F1F2040201F3F4038403F"
    "631408146307087008076151494543007F41410002040810200041417F0004020102044040404040"
    "000102040020545454787F484444383844444420384444487F3854545418087E0901020C5252523E"
    "7F0804047800447D40002040443D007F1028440000417F40007C041804787C080404783844444438"
    "7C14141408081414187C7C080404084854545420043F4440203C4040207C1C2040201C3C4030403C"
    "44281028440C5050503C4464544C44000836410000007F0000004136080010080810080000000000";

// Pictures that need their own colours or all of their size.
std::vector<uint8_t> paintLarge(int layer) {
  std::vector<uint8_t> px(size_t(kTextureSize) * kTextureSize * 4, 255);
  constexpr float kStep = float(kDrawn) / kTextureSize;
  for (int y = 0; y < kTextureSize; ++y)
    for (int x = 0; x < kTextureSize; ++x) {
      float fx = float(x) * kStep, fy = float(y) * kStep, dx = float(x) / (kTextureSize - 1) * 2 - 1, dy = float(y) / (kTextureSize - 1) * 2 - 1;
      float r = std::sqrt(dx * dx + dy * dy), angle = std::atan2(dy, dx) / 6.283185307f + .5f;
      float rough = noise(fx, fy, 4, 81) * .5f + noise(fx, fy, 8, 82) * .3f + noise(fx, fy, 16, 83) * .2f, grain = hash(x, y, layer) - .5f;
      V3 c;
      switch (layer) {
        case kFire: {  // black at the edge: it is added to what is behind
          float v = std::clamp((1 - r - (rough - .5f) * .9f) * 1.7f, 0.0f, 1.0f) * std::clamp((1 - r) * 5, 0.0f, 1.0f);
          c = V3{1, 1, 1} * (v * (.65f + .5f * rough));
          break;
        }
        case kShock: {
          float ray = noise(angle * kDrawn, r * 4, 32, 84) * .6f + noise(angle * kDrawn, r * 2, 64, 85) * .4f;
          float edge = std::clamp(1 - std::abs(r - .93f) * 22, 0.0f, 1.0f), inner = std::pow(std::clamp((r - .35f) / .58f, 0.0f, 1.0f), 2.5f) * (r < .95f ? .55f : 0) * (.4f + ray);
          c = V3{1, 1, 1} * edge + V3{1, .72f, .4f} * inner;
          break;
        }
        case kRug: {  // bands and lozenges
          float u = fx / 32, v = fy / 32, k = std::abs(std::fmod(u * 4, 2.0f) - 1) + std::abs(std::fmod(v * 4, 2.0f) - 1);
          int band = int(v * 8) % 8;
          c = band == 0 || band == 7 ? V3{.72f, .68f, .5f} : k < .5f ? V3{.78f, .74f, .56f} : k < .8f ? V3{.10f, .22f, .20f} : k > 1.6f ? V3{.55f, .2f, .13f} : V3{.13f, .36f, .28f};
          c = c * (.8f + .3f * rough + grain * .3f) * ((x % 4) < 2 ? 1.05f : .92f);
          break;
        }
        case kHazard: {
          bool dark = (x + y) % 64 < 32;
          float worn = noise(fx, fy, 16, 99) * .4f + noise(fx, fy, 32, 100) * .3f;
          c = (dark ? V3{.09f, .09f, .08f} : V3{.80f, .66f, .12f}) * (.62f + worn + grain * .2f);
          break;
        }
        case kFont: {  // 16 letters across, each in a field of 16 by 24, dots of 2 by 2
          int letter = y / 24 * 16 + x / 16, column = (x % 16 - 2) / 2, row = (y % 24 - 4) / 2;
          if (letter < 96 && x % 16 >= 2 && column < 5 && y % 24 >= 4 && row < 7) {
            auto digit = [](char h) { return h <= '9' ? h - '0' : h - 'A' + 10; };
            const char* at = kLetters + letter * 10 + column * 2;
            if ((digit(at[0]) * 16 + digit(at[1])) >> row & 1) c = {1, 1, 1};
          }
          break;
        }
        default: break;
      }
      for (int i = 0; i < 3; ++i) px[size_t(y * kTextureSize + x) * 4 + size_t(i)] = uint8_t(std::clamp(c[i], 0.0f, 1.0f) * 255 + .5f);
    }
  return px;
}

// Ground and rock are seen from close by and far away, so they are worked out at full size: a relief,
// lit from one side.
static std::vector<uint8_t> naturalTexture(int layer) {
  constexpr int n = kTextureSize;
  std::vector<float> high(size_t(n * n)), tone(high.size());
  auto small = [](int i) { return (float(i) + .5f) * float(kDrawn) / n; };
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      float fx = small(x), fy = small(y), h = 0, t = 0;
      if (layer == kDirt) {
        for (int k = 0, cells = 4; k < 5; ++k, cells *= 2) h += (noise(fx, fy, cells, 200 + k) - .5f) * .55f / std::pow(float(cells), .8f);
        t = (noise(fx, fy, 3, 210) - .5f) * .16f + (noise(fx, fy, 24, 211) - .5f) * .10f;
        for (int grid : {14, 34}) {  // stones, few and small ones, of two sizes
          float gx = fx / kDrawn * float(grid), gy = fy / kDrawn * float(grid);
          for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
              int cx = int(std::floor(gx)) + i, cy = int(std::floor(gy)) + j, wx = (cx + grid) % grid, wy = (cy + grid) % grid;
              if (hash(wx, wy, 220 + grid) > .30f) continue;
              float dx = gx - (float(cx) + .2f + .6f * hash(wx, wy, 221)), dy = (gy - (float(cy) + .2f + .6f * hash(wx, wy, 222))) * (1 + .6f * hash(wx, wy, 223));
              float r = .14f + .22f * hash(wx, wy, 224), d = std::sqrt(dx * dx + dy * dy) / r;
              if (d < 1) {
                h += std::sqrt(1 - d * d) * r / float(grid) * 2.2f;
                t += (hash(wx, wy, 225) - .35f) * .22f;
              } else if (d < 1.35f) t -= .07f;
            }
        }
      } else {
        float warp = (noise(fx, fy, 4, 230) - .5f) * 9;
        for (int k = 0, cells = 3; k < 5; ++k, cells *= 2) {  // layers of stone, broken across
          float ridge = 1 - std::abs(noise(fx + warp, fy, cells, 231 + k) * 2 - 1);
          h += ridge * ridge * 1.3f / float(cells * 2);
        }
        float bed = fy + warp * .55f, strata = noise(3, bed, 13, 240);
        h += strata * .075f;
        t = (strata - .5f) * .20f + (noise(fx, fy, 5, 241) - .5f) * .16f + (noise(fx, fy, 48, 242) - .5f) * .08f;
        float crack = std::abs(noise(fx + warp * .4f, fy * .8f, 5, 243) - .5f);
        if (crack < .022f) h -= .05f, t -= .13f * (1 - crack / .022f);
      }
      high[size_t(y * n + x)] = h;
      tone[size_t(y * n + x)] = t;
    }
  auto at = [&](int x, int y) { return high[size_t((y & (n - 1)) * n + (x & (n - 1)))]; };
  std::vector<uint8_t> out(size_t(n * n * 4), 255);
  const float steep = layer == kDirt ? 17.0f : 20.0f;
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      float lit = std::clamp((at(x - 1, y) - at(x + 1, y)) * steep * .5f + (at(x, y + 1) - at(x, y - 1)) * steep * .8f, -.30f, .34f);
      float v = .45f + lit + tone[size_t(y * n + x)] + (hash(x, y, 250) - .5f) * .05f, warm = tone[size_t(y * n + x)] * .25f;
      size_t i = size_t(y * n + x) * 4;
      out[i] = uint8_t(std::clamp(v + warm, .04f, 1.0f) * 255);
      out[i + 1] = uint8_t(std::clamp(v, .04f, 1.0f) * 255);
      out[i + 2] = uint8_t(std::clamp(v - warm, .04f, 1.0f) * 255);
    }
  return out;
}

// Skin, cloth, leather and hair at full size: people are looked at from close by.
static std::vector<uint8_t> wornTexture(int layer) {
  constexpr int n = kTextureSize;
  std::vector<uint8_t> out(size_t(n * n * 4), 255);
  for (int y = 0; y < n; ++y)
    for (int x = 0; x < n; ++x) {
      float fx = float(x) * kDrawn / n, fy = float(y) * kDrawn / n, grain = hash(x, y, layer) - .5f, v = .5f;
      if (layer == kCloth) {  // folds that hang, and a twill weave
        float fold = noise(fx, fy * .5f, 6, 300) * .6f + noise(fx + noise(fx, fy, 4, 301) * 6, fy * .5f, 12, 302) * .4f;
        v = .5f + (fold - .5f) * .36f + (((x + y) / 2) % 4 < 2 ? .022f : -.022f) + grain * .07f + (noise(fx, fy, 32, 303) - .5f) * .07f;
      } else if (layer == kLeather) {  // creases, and wear on the high places
        float wide = noise(fx, fy, 5, 310), fine = noise(fx + wide * 4, fy, 22, 311), crease = std::abs(noise(fx + wide * 5, fy * .8f, 9, 312) - .5f);
        v = .47f + (wide - .5f) * .26f + (fine - .5f) * .14f + grain * .05f - (crease < .035f ? .14f * (1 - crease / .035f) : 0) + (wide > .68f ? (wide - .68f) * .5f : 0);
      } else if (layer == kFlesh) {
        v = .5f + (noise(fx, fy, 6, 320) - .5f) * .09f + (noise(fx, fy, 40, 321) - .5f) * .05f + grain * .03f;
      } else if (layer == kHair) {  // strands along v, with a band of light across them
        float strand = noise(fx + noise(fx, fy, 3, 330) * 3, fy * .12f, 48, 331), lock = noise(fx, fy * .25f, 10, 332);
        v = .30f + strand * .34f + lock * .22f + .20f * std::pow(.5f + .5f * std::sin(fy / kDrawn * 6.283f), 6.0f) + grain * .06f;
      } else if (layer == kMetal) {  // brushed, with stains
        v = .52f + (noise(fx * .12f, fy, 40, 360) - .5f) * .15f + (noise(fx, fy, 6, 361) - .5f) * .17f + (noise(fx, fy, 20, 362) - .5f) * .08f + grain * .03f;
      } else if (layer == kChina) {  // enamel: smooth, a little stained, never quite clean
        v = .80f + (noise(fx, fy, 4, 370) - .5f) * .10f + grain * .012f - (noise(fx, fy, 14, 371) > .80f ? .05f : 0);
      } else {  // worn plate: scratches, dents, bare metal where it has rubbed
        float dent = noise(fx, fy, 5, 340), rub = noise(fx, fy, 14, 341) * .6f + noise(fx, fy, 40, 342) * .4f;
        float s1 = std::abs(noise(fx + fy * .7f, fy * .10f, 40, 343) - .5f), s2 = std::abs(noise(fx * .10f, fy + fx * .4f, 36, 344) - .5f);
        v = .47f + (dent - .5f) * .16f + grain * .05f + (rub > .66f ? .16f : rub < .34f ? -.08f : 0) + (s1 < .010f ? .13f : 0) + (s2 < .008f ? -.11f : 0);
      }
      size_t i = size_t(y * n + x) * 4;
      out[i] = out[i + 1] = out[i + 2] = uint8_t(std::clamp(v, .03f, 1.0f) * 255);
    }
  return out;
}

// A face, unrolled: its middle at u 0, chin at the bottom. The heights are those of the head that
// game/models/src/people.py writes. Our own faces, of nobody in particular.
static std::vector<uint8_t> faceTexture(int layer) {
  constexpr int n = kTextureSize;
  const bool mary = layer == kFaceMary, old = layer == kFaceOld, talon = layer == kFaceTalon;
  const V3 skin = mary ? V3{.62f, .435f, .33f} : old ? V3{.56f, .385f, .285f} : talon ? V3{.60f, .42f, .31f} : V3{.58f, .40f, .295f};
  const V3 lips = mary ? V3{.50f, .17f, .15f} : skin.x > 0 ? V3{skin.x * .82f, skin.y * .66f, skin.z * .66f} : skin;
  const V3 brow = old ? V3{.38f, .36f, .34f} : V3{.07f, .05f, .045f};
  // Where each ring of the head comes to lie, as a share of the way from the neck to the crown.
  const float ringZ[12] = {-.045f, .010f, .030f, .050f, .075f, .110f, .140f, .170f, .210f, .245f, .270f, .285f};
  const float ringX[12] = {-.014f, -.008f, .012f, .021f, .021f, .019f, .016f, .012f, .008f, .002f, 0, 0};
  float way[12] = {};
  for (int i = 1; i < 12; ++i) way[i] = way[i - 1] + std::hypot(ringZ[i] - ringZ[i - 1], ringX[i] - ringX[i - 1]);
  auto bell = [](float a, float b) { return std::exp(-a * a - b * b); };
  auto mix = [](V3 a, V3 b, float t) { return a + (b - a) * std::clamp(t, 0.0f, 1.0f); };
  auto soft = [](float edge0, float edge1, float x) { float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  std::vector<uint8_t> out(size_t(n * n * 4), 255);
  for (int py = 0; py < n; ++py)
    for (int px = 0; px < n; ++px) {
      float t = (1 - (float(py) + .5f) / n) * way[11], z = ringZ[11];
      for (int i = 1; i < 12; ++i)
        if (t <= way[i]) { z = ringZ[i - 1] + (ringZ[i] - ringZ[i - 1]) * (t - way[i - 1]) / (way[i] - way[i - 1]); break; }
      float u = (float(px) + .5f) / n, a = (u > .5f ? u - 1 : u) * 6.283185307f, y = std::abs(a) < 1.6f ? .074f * std::sin(a) : (a > 0 ? .074f : -.074f);
      const float s = std::abs(y), front = std::abs(a) < 1.45f ? 1.0f : 0.0f, fx = float(px) * kDrawn / n, fy = float(py) * kDrawn / n;
      V3 c = skin;
      float shade = 1 + (noise(fx, fy, 10, 350) - .5f) * .10f + (noise(fx, fy, 48, 351) - .5f) * .06f + (hash(px, py, 352) - .5f) * .03f;
      if (front > 0) {
        shade *= 1 - .34f * bell((s - .030f) / .017f, (z - .147f) / .014f);          // sockets
        shade *= 1 - .22f * bell((s - .0145f) / .006f, (z - .122f) / .024f);          // sides of the nose
        shade *= 1 + .12f * bell((s - .040f) / .017f, (z - .113f) / .013f);           // cheekbones
        shade *= 1 - (mary ? .10f : .20f) * bell((s - .046f) / .014f, (z - .080f) / .020f);  // hollow below them
        shade *= 1 - .30f * bell(y / .017f, (z - .052f) / .006f);                     // under the lip
        shade *= 1 + .08f * bell(y / .022f, (z - .200f) / .020f);
        shade *= 1 - .18f * bell(y / .0035f, (z - .083f) / .006f);                    // between nose and lip
        shade *= 1 - .55f * bell((s - .0075f) / .0034f, (z - .0895f) / .0026f);       // nostrils
        c = mix(c, V3{skin.x * 1.05f, skin.y * .86f, skin.z * .84f}, .5f * bell((s - .040f) / .018f, (z - .105f) / .016f));  // blood in the cheeks
      }
      shade *= 1 - .30f * (1 - soft(.012f, .046f, z));  // under the chin
      if (!mary && !old && front > 0) {  // unshaven
        float beard = soft(.098f, .070f, z) * soft(.004f, .030f, z) + .7f * bell(y / .020f, (z - .083f) / .006f);
        c = mix(c, {.21f, .17f, .15f}, beard * (talon ? .20f : .34f) * (.6f + .8f * hash(px, py, 353)));
      }
      if (old && front > 0) {
        auto wrinkle = [&](float off, float strong) { shade *= 1 - strong * std::exp(-off * off / (.0011f * .0011f)); };
        for (float at : {.186f, .197f, .208f}) if (s < .046f) wrinkle(z - at - .002f * std::sin(y * 130 + at * 900), .30f);
        if (z < .100f && z > .052f) wrinkle(s - .0195f - (.100f - z) * .34f, .42f);   // from the nose to the mouth
        if (s > .046f && s < .066f) for (int k = -1; k <= 1; ++k) wrinkle(z - .142f - float(k) * (s - .044f) * .42f, .30f);
        if (s > .016f && s < .046f) wrinkle(z - .1275f + .35f * (s - .031f) * (s - .031f) * 40, .32f);  // bags
        if (s < .010f && z > .150f && z < .176f) wrinkle(s - .0055f, .30f);
      }
      c = c * shade;
      if (front > 0) {
        // Mouth.
        float corner = mary ? .0225f : .025f, line = .0705f + (mary ? .0015f : -.0006f) * (s / corner) * (s / corner), inside = 1 - (s / corner) * (s / corner);
        if (inside > 0) {
          float up = (mary ? .0068f : .0045f) * inside * (1 - .28f * std::exp(-y * y / (.004f * .004f))), low = (mary ? .0088f : .0062f) * inside;
          if (z > line - low && z < line + up) c = mix(c, lips * (z > line ? .80f : 1.02f + .16f * bell(y / .010f, (z - line + low * .45f) / .0026f)), .85f);
          c = mix(c, {.10f, .045f, .04f}, 1.15f * std::exp(-(z - line) * (z - line) / (.0011f * .0011f)));
        }
        // Eyes.
        const float ey = s - .0315f, ez = z - .1415f, slant = ey * .10f, wide = .0145f;
        float lid = (mary ? .0070f : old ? .0048f : .0056f) * (1 - (ey / wide) * (ey / wide)), under = .0052f * (1 - (ey / wide) * (ey / wide));
        if (std::abs(ey) < wide && ez - slant < lid && ez - slant > -under) {
          V3 eye = V3{.72f, .69f, .65f} * (1 - .30f * soft(.002f, .007f, ez - slant) - .25f * soft(.008f, .0145f, std::abs(ey)));
          float r = std::hypot(ey, ez - slant - .0005f);
          eye = mix(eye, mix(V3{.20f, .115f, .06f}, V3{.09f, .05f, .03f}, soft(.0025f, .0060f, r)), soft(.0066f, .0058f, r));
          eye = mix(eye, {.015f, .012f, .012f}, soft(.0031f, .0025f, r));
          eye = mix(eye, {1.4f, 1.4f, 1.4f}, soft(.0013f, .0007f, std::hypot(y - (y > 0 ? .0315f : -.0315f) - .0018f, ez - .0024f)));  // a light in it
          c = eye;
        }
        if (std::abs(ey) < wide * 1.12f) {
          float top = lid + slant - ez, bottom = -under + slant - ez;
          c = mix(c, {.05f, .035f, .03f}, (mary ? 1.25f : .95f) * std::exp(-top * top / ((mary ? .0017f : .0012f) * (mary ? .0017f : .0012f))));
          c = mix(c, c * .62f, std::exp(-bottom * bottom / (.0009f * .0009f)));
          float fold = lid + slant + .0042f - ez;
          c = mix(c, c * .70f, std::exp(-fold * fold / (.0010f * .0010f)));
        }
        // Brows: thick inside, thin and lower outside.
        float along = (s - .0125f) / (mary ? .040f : .043f);
        if (along > 0 && along < 1) {
          float mid = .1605f + (mary ? .0065f : .0040f) * std::sin(along * 2.6f) - .0035f * along, thick = (mary ? .0019f : old ? .0038f : .0034f) * (1 - .62f * along) * std::min(along * 9, 1.0f);
          float hairs = .65f + .5f * hash(px, py / 2, 354);
          c = mix(c, brow, hairs * soft(thick * 1.5f, thick * .5f, std::abs(z - mid)));
        }
      }
      size_t i = size_t(py * n + px) * 4;
      for (int k = 0; k < 3; ++k) out[i + size_t(k)] = uint8_t(std::clamp(c[k] * .5f, 0.0f, 1.0f) * 255);
    }
  return out;
}

std::vector<uint8_t> buildTexture(int layer) {
  if (layer >= kFaceTalon && layer <= kFaceOld) return faceTexture(layer);
  if (layer == kCloth || layer == kLeather || layer == kFlesh || layer == kHair || layer == kArmor || layer == kMetal || layer == kChina) return wornTexture(layer);
  if (layer == kDirt || layer == kRock) return naturalTexture(layer);
  if (layer == kFire || layer == kShock || layer == kRug || layer == kFont || layer == kHazard) return paintLarge(layer);
  std::vector<uint8_t> px(size_t(kDrawn * kDrawn * 4));
  for (int y = 0; y < kDrawn; ++y)
    for (int x = 0; x < kDrawn; ++x) {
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
        case kGlow: v = 1 - .55f * std::pow(std::abs(fy - 31.5f) / 31.5f, 3.0f); break;  // a tube, brightest along the middle
        case kArmor: {  // worn plate: scuffed edges, a few rivets, scratches
          int edge = std::min({x, y, 63 - x, 63 - y});
          bool rivet = (x % 32 - 6) * (x % 32 - 6) + (y % 32 - 6) * (y % 32 - 6) < 5;
          float scratch = noise(fx + fy * .3f, fy * .15f, 32, 61) > .80f ? .16f : 0;
          v = .46f + noise(fx, fy, 4, 62) * .16f + (noise(fx, fy, 16, 63) - .5f) * .22f + grain + (rivet ? .22f : 0) + scratch + (edge == 0 ? -.2f : edge < 3 ? .1f : 0);
          break;
        }
        case kCloth: v = .46f + (noise(fx, fy * .3f, 8, 64) - .5f) * .34f + ((x + y) % 2 ? .05f : -.05f) + (y % 16 == 0 ? -.1f : 0) + grain; break;
        case kLeather: v = .46f + (noise(fx, fy, 8, 65) - .5f) * .3f - (std::abs(noise(fx, fy, 16, 66) - .5f) < .05f ? .13f : 0) + grain; break;
        case kMetal: v = .52f + (noise(fx * .12f, fy, 32, 67) - .5f) * .22f + (noise(fx, fy, 8, 68) - .5f) * .2f + grain; break;
        case kFlesh: v = .54f + (noise(fx, fy, 8, 69) - .5f) * .14f + (noise(fx, fy, 32, 70) - .5f) * .08f + grain * .6f; break;
        case kPlaster: v = .56f + (noise(fx, fy, 8, 71) - .5f) * .1f + (noise(fx, fy, 32, 72) - .5f) * .2f + grain * .7f; break;
        case kPlanks: {  // boards along x, four to a picture, each cut somewhere
          int row = y / 16, end = (row * 23 + 9) % 64;
          float shade = hash(row, (x + 64 - end) / 64, 73) * .16f;
          v = .42f + shade + (noise(fx * .5f, fy * 2 + float(row) * 7, 16, 74) - .5f) * .3f + grain * .6f + (y % 16 == 0 ? -.3f : y % 16 == 1 ? .08f : 0) + (x == end ? -.28f : 0);
          break;
        }
        case kTiles: {
          int gx = x % 16, gy = y % 16;
          v = .55f + hash(x / 16, y / 16, 75) * .1f + (noise(fx, fy, 16, 76) - .5f) * .3f + grain * .6f + (gx == 0 || gy == 0 ? -.32f : gx == 1 || gy == 1 ? .08f : 0);
          break;
        }
        case kDirt: v = .44f + (noise(fx, fy, 4, 77) - .5f) * .2f + (noise(fx, fy, 32, 78) - .5f) * .34f + (hash(x, y, 79) > .96f ? .22f : 0) + grain; break;
        case kRock: v = .44f + (noise(fx, fy * 2, 4, 86) - .5f) * .4f + (noise(fx, fy * 2, 16, 87) - .5f) * .3f - (std::abs(noise(fx, fy * 2, 8, 88) - .5f) < .04f ? .2f : 0) + grain; break;
        case kStone: {  // big blocks, half a block shifted in every other row
          int row = y / 16, sx = (x + (row % 2) * 16) % 32;
          v = .5f + hash((x + (row % 2) * 16) / 32 % 2, row, 89) * .1f + (noise(fx, fy, 16, 90) - .5f) * .26f + grain + (y % 16 == 0 || sx == 0 ? -.28f : y % 16 == 1 || sx == 1 ? .12f : 0);
          break;
        }
        case kChecker: {  // white and dark squares made of small tiles, dirty
          bool pale = (x / 32 + y / 32) % 2;
          float dirt = (noise(fx, fy, 4, 101) - .5f) * .25f + (noise(fx, fy, 16, 102) - .5f) * .3f;
          v = (pale ? .74f : .13f) + dirt * (pale ? 1 : .4f) + grain * .5f - (x % 8 == 0 || y % 8 == 0 ? (pale ? .16f : .05f) : 0);
          break;
        }
        case kCorrugated: v = .44f + .26f * std::sin(fx * 6.283185307f / 8) + (noise(fx, fy * .25f, 16, 103) - .5f) * .22f + grain * .6f; break;
        case kWood: v = .46f + (noise(fx * .25f, fy * 2, 16, 91) - .5f) * .34f + (noise(fx * .5f, fy, 4, 92) - .5f) * .14f + grain * .6f; break;
        case kTrim: v = .8f + ((x + y) % 16 < 8 ? .15f : 0); break;
        case kSkin: v = .45f + noise(fx, fy, 8, 51) * .35f + (noise(fx, fy, 16, 52) > .62f ? -.18f : 0) + grain; break;
      }
      uint8_t c = uint8_t(std::clamp(v, 0.0f, 1.0f) * 255);
      size_t i = size_t(y * kDrawn + x) * 4;
      px[i] = px[i + 1] = px[i + 2] = c;
      px[i + 3] = 255;
    }
  return layer == kGlow ? enlarge(px, 0, layer) : enlarge(px, .6f, layer);
}

}  // namespace prey
