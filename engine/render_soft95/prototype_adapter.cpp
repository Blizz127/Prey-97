// [1995-verified] Hands the 1995 map, textures and baked light to the GPU renderer.
#include "prototype_adapter.hpp"

#include <algorithm>
#include <functional>
#include <numeric>

#include "formats.hpp"

namespace prey {
namespace {
V3 scaled(V v, double units) { return {float(v.x / units), float(v.y / units), float(v.z / units)}; }
V3 plain(V v) { return {float(v.x), float(v.y), float(v.z)}; }
}  // namespace

// Every solid of the tree as a convex brush, cut off at the edge of the room.
static void addBrushes(Map& m, const Blocks95& tree, float units) {
  std::vector<Plane> path;
  const Box& room = m.sectors[0].box;
  for (int i = 0; i < 3; ++i) {
    V3 n;
    n[i] = 1;
    path.push_back({n, room.max[i]});
    path.push_back({-n, -room.min[i]});
  }
  std::function<void(int)> visit = [&](int at) {
    const Blocks95::Node& n = tree.nodes[size_t(at)];
    path.push_back({n.normal, -n.d / units});
    if (n.back >= 0) {
      visit(n.back);
    } else if (auto faces = neededPlanes(path); faces.size() >= 4) {
      Brush b;
      b.solid = makeSolid(std::move(faces));
      b.materials.assign(b.solid.faces.size(), "auto");
      m.brushes.push_back(std::move(b));
    }
    path.back() = {-n.normal, n.d / units};
    if (n.front >= 0) visit(n.front);
    path.pop_back();
  };
  visit(0);
}

// Parts of the 1995 map were compiled as open space although a floor or wall is drawn there,
// so its own program lets you fall through. Put a thin plate behind every such polygon.
static void addPlates(Map& m, const Bsp& bsp, float units) {
  constexpr float kThick = 0.1f;
  const Blocks95& tree = m.prototype->blocks;
  for (const Poly& p : bsp.polys) {
    std::vector<V3> c;
    for (int id : p.v) c.push_back(scaled({bsp.x[size_t(id)], bsp.y[size_t(id)], bsp.z[size_t(id)]}, units));
    V3 n, middle;
    for (size_t i = 0; i < c.size(); ++i) {
      n = n + cross(c[i] - c[0], c[(i + 1) % c.size()] - c[0]);
      middle = middle + c[i] * (1 / float(c.size()));
    }
    if (length(n) < 2e-4f) continue;
    n = normalize(n);
    bool hollow = false;
    for (size_t i = 0; i <= c.size() && !hollow; ++i) {
      V3 at = i < c.size() ? c[i] + (middle - c[i]) * 0.1f : middle;
      hollow = tree.touching((at - n * 0.02f) * units, 0) < 0;
    }
    if (!hollow) continue;
    std::vector<Plane> faces{{n, dot(n, middle)}, {-n, kThick - dot(n, middle)}};
    for (size_t i = 0; i < c.size(); ++i) {
      V3 side = cross(c[(i + 1) % c.size()] - c[i], n);
      if (length(side) > 1e-4f) faces.push_back({normalize(side), dot(normalize(side), c[i])});
    }
    faces = neededPlanes(std::move(faces));
    if (faces.size() < 4) continue;
    Brush b;
    b.solid = makeSolid(std::move(faces));
    b.materials.assign(b.solid.faces.size(), "auto");
    m.brushes.push_back(std::move(b));
  }
}

Map loadPrototypeMap(const std::string& root, bool exact) {
  auto src = loadPrototype95(root);
  auto out = std::make_shared<Prototype95>();
  out->units = exact ? Prototype95::kExactUnits : Prototype95::kGameUnits;

  std::map<std::string, int> layer;
  std::vector<std::string> names{"PREY22"};  // the sky
  for (const Poly& p : src.bsp.polys) names.push_back(p.tex);
  for (const std::string& name : names) {
    const Tex& t = src.textures.at(name);
    if (t.w != Prototype95::kTextureSize || t.h != t.w || t.mips.size() != 6)
      throw std::runtime_error("texture " + name + " on a wall is not 64x64 with 7 sizes");
    if (!layer.emplace(name, int(out->textures.size())).second) continue;
    auto& levels = out->textures.emplace_back();
    out->names.push_back(name);
    levels.push_back(t.px);
    levels.insert(levels.end(), t.mips.begin(), t.mips.end());
  }

  for (size_t i = 0; i < src.colormap.size(); ++i) {
    const unsigned char* c = &src.palette[size_t(src.colormap[i]) * 3];
    out->colors.insert(out->colors.end(), {c[0], c[1], c[2], 255});
  }

  // The brightness blocks of all polygons in one picture, tallest first, left to right in rows.
  std::vector<int> order(src.bsp.polys.size());
  std::iota(order.begin(), order.end(), 0);
  auto shade = [&](int i) -> const Shade& { return src.shades.at(src.bsp.polys[size_t(i)].id); };
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return shade(a).h > shade(b).h; });
  std::vector<std::pair<int, int>> corner(order.size());
  int x = 0, y = 0, row = 0;
  for (int i : order) {
    const Shade& s = shade(i);
    const int columns = s.w - 1, rows = s.h - 1;
    if (columns > Prototype95::kLightWidth) throw std::runtime_error("light map too wide");
    if (x + columns > Prototype95::kLightWidth) { x = 0; y += row; row = 0; }
    corner[size_t(i)] = {x, y};
    x += columns;
    row = std::max(row, rows);
  }
  out->lightHeight = y + row;
  out->light.resize(size_t(out->lightHeight) * Prototype95::kLightWidth * 4);
  for (int i : order) {
    const Shade& s = shade(i);
    for (int v = 0; v < s.h - 1; ++v)
      for (int u = 0; u < s.w - 1; ++u) {
        size_t at = (size_t(corner[size_t(i)].second + v) * Prototype95::kLightWidth + size_t(corner[size_t(i)].first + u)) * 4;
        std::fill_n(&out->light[at], 4, uint8_t(blockLight(s, u, v)));
      }
  }

  for (size_t i = 0; i < src.bsp.polys.size(); ++i) {
    const Poly& p = src.bsp.polys[i];
    std::vector<Prototype95::Vertex> fan;
    for (int id : p.v) {
      V at{src.bsp.x[size_t(id)], src.bsp.y[size_t(id)], src.bsp.z[size_t(id)]};
      double u, v;
      src.uv(p, at, u, v);
      const Shade& s = shade(int(i));
      fan.push_back({scaled(at, out->units), {float(u), float(v), float(layer.at(p.tex))}, float(corner[i].first), float(corner[i].second),
                     float(s.w - 1), float(s.h - 1)});
    }
    out->polygons.push_back({int(out->vertices.size()), int(fan.size() - 2) * 3});
    for (size_t k = 1; k + 1 < fan.size(); ++k)
      for (size_t n : {size_t(0), k, k + 1}) out->vertices.push_back(fan[n]);
  }

  for (const Node95& n : src.bsp.nodes) out->blocks.nodes.push_back({plain(n.normal), float(n.d), n.front, n.back, n.block});
  out->blocks.blocks = src.blocks;

  Map m;
  Box bounds{out->vertices[0].position, out->vertices[0].position};
  for (const auto& v : out->vertices)
    for (int i = 0; i < 3; ++i) {
      bounds.min[i] = std::min(bounds.min[i], v.position[i]);
      bounds.max[i] = std::max(bounds.max[i], v.position[i]);
    }
  m.sectors.push_back({"demo4", "slate", bounds, {0, 0, 1}});
  m.spawnSector = m.prototypeSector = 0;
  m.exact95 = exact;
  Camera95 c = startCamera(src.bsp);
  m.spawnEye = scaled(c.eye, out->units);
  m.spawnYaw = float(std::atan2(c.forward.y, c.forward.x));
  m.spawnPitch = float(std::asin(std::clamp(c.forward.z, -1.0, 1.0)));
  const float units = out->units;
  m.prototype = std::move(out);
  if (!exact) {
    addBrushes(m, m.prototype->blocks, units);
    addPlates(m, src.bsp, units);
  }
  return m;
}

std::vector<CameraPose> loadPrototypeDemo(const std::string& path) {
  std::vector<CameraPose> out;
  for (const Camera95& c : loadDemo(path)) out.push_back({scaled(c.eye, Prototype95::kExactUnits), plain(c.forward), plain(c.right)});
  return out;
}

}  // namespace prey
