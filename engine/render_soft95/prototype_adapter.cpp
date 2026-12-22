// [1995-verified] Hands the 1995 map, textures and baked light to the GPU renderer.
#include "prototype_adapter.hpp"

#include <algorithm>
#include <numeric>

#include "formats.hpp"

namespace prey {
namespace {
constexpr double kScale = 1.0 / Prototype95::kUnits;
V3 scaled(V v) { return {float(v.x * kScale), float(v.y * kScale), float(v.z * kScale)}; }
V3 plain(V v) { return {float(v.x), float(v.y), float(v.z)}; }
}  // namespace

Map loadPrototypeMap(const std::string& root) {
  auto src = loadPrototype95(root);
  auto out = std::make_shared<Prototype95>();

  std::map<std::string, int> layer;
  std::vector<std::string> names{"PREY22"};  // the sky
  for (const Poly& p : src.bsp.polys) names.push_back(p.tex);
  for (const std::string& name : names) {
    const Tex& t = src.textures.at(name);
    if (t.w != Prototype95::kTextureSize || t.h != t.w || t.mips.size() != 6)
      throw std::runtime_error("texture " + name + " on a wall is not 64x64 with 7 sizes");
    if (!layer.emplace(name, int(out->textures.size())).second) continue;
    auto& levels = out->textures.emplace_back();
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
      fan.push_back({scaled(at), {float(u), float(v), float(layer.at(p.tex))}, float(corner[i].first), float(corner[i].second),
                     float(s.w - 1), float(s.h - 1)});
    }
    for (size_t k = 1; k + 1 < fan.size(); ++k)
      for (size_t n : {size_t(0), k, k + 1}) out->vertices.push_back(fan[n]);
  }

  for (const Node95& n : src.bsp.nodes) out->blocks.nodes.push_back({plain(n.normal), float(n.d), n.front, n.back, n.block});
  out->blocks.blocks = src.blocks;

  Map m;
  Box bounds{out->vertices[0].position, out->vertices[0].position};
  for (const auto& v : out->vertices)
    for (int i = 0; i < 3; ++i) {
      bounds.min[i] = std::min(bounds.min[i], v.position[i] - 1);
      bounds.max[i] = std::max(bounds.max[i], v.position[i] + 1);
    }
  m.sectors.push_back({"demo4_bsp", "slate", bounds, {0, 0, 1}});
  m.spawnSector = 0;
  Camera95 c = startCamera(src.bsp);
  m.spawnEye = scaled(c.eye);
  m.spawnYaw = float(std::atan2(c.forward.y, c.forward.x));
  m.spawnPitch = float(std::asin(std::clamp(c.forward.z, -1.0, 1.0)));
  m.prototype = std::move(out);
  return m;
}

std::vector<CameraPose> loadPrototypeDemo(const std::string& path) {
  std::vector<CameraPose> out;
  for (const Camera95& c : loadDemo(path)) out.push_back({scaled(c.eye), plain(c.forward), plain(c.right)});
  return out;
}

}  // namespace prey
