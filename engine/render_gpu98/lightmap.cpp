#include "lightmap.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

namespace prey {
namespace {

constexpr float kLift = 0.02f;       // samples float this far off their surface
constexpr float kInset = 0.03f;      // and stay this far inside its outline
constexpr float kLampGain = 0.7f;
constexpr float kReflect = 0.7f;       // surfaces keep part of the light, or rooms turn flat
constexpr int kRays = 96;
constexpr int kLampPortals = 2;      // how many portals direct light may cross
constexpr int kBouncePortals = 6;
constexpr float kBounceSpacing = 3;  // bounced light is this much coarser than direct

// Where a segment enters a solid, as a fraction of `d`, or 2 if it does not.
// Starting inside counts as entering at 0.
float enters(const Solid& s, V3 o, V3 d, int* face = nullptr) {
  float in = 0, out = 1;
  for (int i = 0; i < 3; ++i) {
    if (std::abs(d[i]) < 1e-9f) {
      if (o[i] < s.bounds.min[i] || o[i] > s.bounds.max[i]) return 2;
      continue;
    }
    float a = (s.bounds.min[i] - o[i]) / d[i], b = (s.bounds.max[i] - o[i]) / d[i];
    in = std::max(in, std::min(a, b) - 1e-4f);
    out = std::min(out, std::max(a, b) + 1e-4f);
  }
  if (in > out) return 2;
  in = 0;
  out = 1;
  int hit = -1;
  for (size_t f = 0; f < s.faces.size(); ++f) {
    float dist = s.faces[f].d - dot(s.faces[f].n, o), speed = dot(s.faces[f].n, d);
    if (std::abs(speed) < 1e-9f) {
      if (dist < 0) return 2;
    } else if (speed < 0) {
      if (dist / speed > in) { in = dist / speed; hit = int(f); }
    } else {
      out = std::min(out, dist / speed);
    }
    if (in >= out) return 2;
  }
  if (face) *face = hit;
  return in;
}

float hash01(uint32_t h) {
  h = (h ^ (h >> 16)) * 0x45d9f3bu;
  h = (h ^ (h >> 16)) * 0x45d9f3bu;
  return float((h ^ (h >> 16)) & 0xffffff) / 16777216.0f;
}

float radicalInverse(uint32_t i) {
  i = (i << 16) | (i >> 16);
  i = ((i & 0x55555555u) << 1) | ((i & 0xaaaaaaaau) >> 1);
  i = ((i & 0x33333333u) << 2) | ((i & 0xccccccccu) >> 2);
  i = ((i & 0x0f0f0f0fu) << 4) | ((i & 0xf0f0f0f0u) >> 4);
  i = ((i & 0x00ff00ffu) << 8) | ((i & 0xff00ff00u) >> 8);
  return float(i) * 2.3283064365386963e-10f;
}

// Each index is independent, so the result does not depend on the thread count.
void parallelFor(size_t n, const std::function<void(size_t)>& work) {
  std::atomic<size_t> next{0};
  auto run = [&] { for (size_t i; (i = next++) < n;) work(i); };
  std::vector<std::thread> helpers;
  for (unsigned i = 1; i < std::min(16u, std::thread::hardware_concurrency()); ++i) helpers.emplace_back(run);
  run();
  for (auto& t : helpers) t.join();
}

}  // namespace

Lighting::Lighting(const Map& map, std::vector<V3> ambient, LightOptions options)
    : map_(map), ambient_(std::move(ambient)), options_(options) {
  size_t n = map.sectors.size();
  std::array<int, 6> none;
  none.fill(-1);
  shell_.assign(n, none);
  brushesIn_.resize(n);
  lamps_.resize(n);
  trees_.resize(n);
  for (size_t b = 0; b < map.brushes.size(); ++b) {
    brushesIn_[size_t(map.brushes[b].sector)].push_back(int(b));
    brushFaces_.emplace_back(map.brushes[b].solid.faces.size(), -1);
  }
  for (size_t s = 0; s < n; ++s) buildTree(int(s));
  shelfX_ = shelfHeight_ = 4;  // the corner holds the fully lit luxels

  // Mirror every lamp's position back through each portal chain that leads to it.
  std::function<void(int, const Lamp&)> spread = [&](int sector, const Lamp& lamp) {
    lamps_[size_t(sector)].push_back(lamp);
    if (int(lamp.path.size()) == kLampPortals) return;
    for (size_t i = 0; i < map.portals.size(); ++i) {
      const Portal& p = map.portals[i];
      if (p.to != sector) continue;
      Lamp seen = lamp;
      seen.position = point(map.portals[size_t(p.link)].through, lamp.position);
      seen.path.insert(seen.path.begin(), int(i));
      if (length(seen.position - p.frame.center) < seen.radius + p.half * 1.5f) spread(p.from, seen);
    }
  };
  for (const Light& l : map.lights) spread(l.sector, {l.position, l.color, l.radius, {}});
}

void Lighting::buildTree(int sector) {
  Tree& t = trees_[size_t(sector)];
  t.brushes = brushesIn_[size_t(sector)];
  if (t.brushes.empty()) return;
  auto bounds = [&](int b) -> const Box& { return map_.brushes[size_t(b)].solid.bounds; };
  std::function<void(int, int, int)> split = [&](int at, int first, int count) {
    Box box = bounds(t.brushes[size_t(first)]);
    for (int i = first; i < first + count; ++i)
      for (int k = 0; k < 3; ++k) {
        box.min[k] = std::min(box.min[k], bounds(t.brushes[size_t(i)]).min[k] - 1e-3f);
        box.max[k] = std::max(box.max[k], bounds(t.brushes[size_t(i)]).max[k] + 1e-3f);
      }
    t.nodes[size_t(at)] = {box, -1, first, count};
    if (count <= 4) return;
    int axis = 0;
    for (int k = 1; k < 3; ++k)
      if (box.max[k] - box.min[k] > box.max[axis] - box.min[axis]) axis = k;
    auto from = t.brushes.begin() + first;
    std::nth_element(from, from + count / 2, from + count, [&](int a, int b) {
      return bounds(a).min[axis] + bounds(a).max[axis] < bounds(b).min[axis] + bounds(b).max[axis];
    });
    int left = int(t.nodes.size());
    t.nodes.resize(t.nodes.size() + 2);
    t.nodes[size_t(at)].left = left;
    split(left, first, count / 2);
    split(left + 1, first + count / 2, count - count / 2);
  };
  t.nodes.resize(1);
  split(0, 0, int(t.brushes.size()));
}

// Calls visit(brush) for brushes near the segment a..a+d*limit, until it returns true.
// visit may lower `limit` as it finds nearer things.
template <class F>
bool Lighting::along(int sector, V3 a, V3 d, const float& limit, F&& visit) const {
  const Tree& t = trees_[size_t(sector)];
  if (t.nodes.empty()) return false;
  int stack[64], top = 0;
  stack[top++] = 0;
  while (top) {
    const Tree::Node& n = t.nodes[size_t(stack[--top])];
    float in = 0, out = limit;
    for (int i = 0; i < 3 && in <= out; ++i) {
      if (std::abs(d[i]) < 1e-9f) {
        if (a[i] < n.box.min[i] || a[i] > n.box.max[i]) in = 1e30f;
        continue;
      }
      float p = (n.box.min[i] - a[i]) / d[i], q = (n.box.max[i] - a[i]) / d[i];
      in = std::max(in, std::min(p, q));
      out = std::min(out, std::max(p, q));
    }
    if (in > out) continue;
    if (n.left >= 0) {
      stack[top++] = n.left;
      stack[top++] = n.left + 1;
      continue;
    }
    for (int i = n.first; i < n.first + n.count; ++i)
      if (visit(t.brushes[size_t(i)])) return true;
  }
  return false;
}

int Lighting::add(LightSurface surface) {
  Baked s;
  static_cast<LightSurface&>(s) = std::move(surface);
  int drop = 0;
  for (int i = 1; i < 3; ++i)
    if (std::abs(s.normal[i]) > std::abs(s.normal[drop]) + 1e-3f) drop = i;
  V3 axis;
  axis[drop == 0 ? 1 : 0] = 1;
  s.u = normalize(axis - s.normal * dot(axis, s.normal));
  s.v = cross(s.normal, s.u);
  float u1 = -1e9f, v1 = -1e9f;
  s.u0 = s.v0 = 1e9f;
  for (V3 p : s.polygon) {
    float a = dot(p, s.u), b = dot(p, s.v);
    s.u0 = std::min(s.u0, a);
    s.v0 = std::min(s.v0, b);
    u1 = std::max(u1, a);
    v1 = std::max(v1, b);
    s.middle = s.middle + p * (1.0f / float(s.polygon.size()));
  }
  s.sizeU = std::max(u1 - s.u0, 1e-3f);
  s.sizeV = std::max(v1 - s.v0, 1e-3f);
  // Samples sit exactly on the outline, so neighbouring surfaces meet without a
  // step and filtering never reads outside the surface's own rectangle.
  Grid& g = s.direct;
  g.w = std::clamp(int(std::ceil(s.sizeU / options_.luxel - 1e-3f)) + 1, 2, width_);
  g.h = std::max(int(std::ceil(s.sizeV / options_.luxel - 1e-3f)) + 1, 2);
  g.light.resize(size_t(g.w) * size_t(g.h));
  g.valid.resize(g.light.size());
  s.bounced = g;
  if (shelfX_ + s.direct.w > width_) {
    shelfX_ = 0;
    shelfY_ += shelfHeight_;
    shelfHeight_ = 0;
  }
  s.x = shelfX_;
  s.y = shelfY_;
  shelfX_ += s.direct.w;
  shelfHeight_ = std::max(shelfHeight_, s.direct.h);
  surfaces_.push_back(std::move(s));
  return int(surfaces_.size()) - 1;
}

int Lighting::addShell(LightSurface s, int axis, bool maxSide) {
  int sector = s.sector;
  return shell_[size_t(sector)][size_t(axis * 2 + maxSide)] = add(std::move(s));
}
int Lighting::addBrushFace(LightSurface s, int brush, int face) {
  return brushFaces_[size_t(brush)][size_t(face)] = add(std::move(s));
}
int Lighting::addOther(LightSurface s) { return add(std::move(s)); }
int Lighting::addSkin(LightSurface s) {
  skins_.push_back(add(std::move(s)));
  return skins_.back();
}

LightUv Lighting::uv(int surface, V3 p) const {
  const Baked& s = surfaces_[size_t(surface)];
  return {float(s.x) + 0.5f + (dot(p, s.u) - s.u0) / s.sizeU * float(s.direct.w - 1),
          float(s.y) + 0.5f + (dot(p, s.v) - s.v0) / s.sizeV * float(s.direct.h - 1)};
}

int Lighting::luxels() const {
  int n = 0;
  for (const Baked& s : surfaces_) n += s.direct.w * s.direct.h;
  return n;
}

// The point on the surface nearest to a grid position, pulled slightly inwards.
V3 Lighting::samplePoint(const Baked& s, float fu, float fv) const {
  V3 p = s.u * (s.u0 + fu * s.sizeU) + s.v * (s.v0 + fv * s.sizeV) + s.normal * dot(s.normal, s.middle);
  bool inside = true;
  V3 best;
  float bestDistance = 1e30f;
  for (size_t i = 0; i < s.polygon.size(); ++i) {
    V3 a = s.polygon[i], e = s.polygon[(i + 1) % s.polygon.size()] - a;
    V3 in = normalize(cross(s.normal, e));
    if (dot(in, s.middle - a) < 0) in = -in;
    inside &= dot(p - a, in) >= kInset;
    V3 q = a + e * std::clamp(dot(p - a, e) / std::max(dot(e, e), 1e-12f), 0.0f, 1.0f);
    if (length(q - p) < bestDistance) { bestDistance = length(q - p); best = q; }
  }
  if (!inside) {
    V3 to = s.middle - best;
    p = best + to * std::min(1.0f, kInset * 1.5f / std::max(length(to), 1e-6f));
  }
  return p + s.normal * kLift;
}

bool Lighting::buried(int sector, V3 p) const {
  const Box& room = map_.sectors[size_t(sector)].box;
  for (int i = 0; i < 3; ++i)
    if (p[i] < room.min[i] || p[i] > room.max[i]) return true;
  return along(sector, p, {}, 1.0f, [&](int b) { return penetrates(map_.brushes[size_t(b)].solid, {}, p, 0); });
}

bool Lighting::blocked(int sector, V3 a, V3 b) const {
  return along(sector, a, b - a, 1.0f, [&](int i) { return enters(map_.brushes[size_t(i)].solid, a, b - a) < 1; });
}

bool Lighting::reaches(const Lamp& lamp, int sector, V3 from) const {
  V3 to = lamp.position;
  for (int index : lamp.path) {
    const Portal& p = map_.portals[size_t(index)];
    float before = dot(p.frame.center - from, p.frame.normal), after = dot(to - p.frame.center, p.frame.normal);
    if (before <= 0 || after <= 0) return false;
    V3 at = from + (to - from) * (before / (before + after)), d = at - p.frame.center;
    if (std::abs(dot(d, p.frame.right)) >= p.half || std::abs(dot(d, p.frame.up)) >= p.half) return false;
    if (blocked(sector, from, at)) return false;
    from = point(p.through, at);
    to = point(p.through, to);
    sector = p.to;
  }
  return !blocked(sector, from, to);
}

V3 Lighting::direct(int sector, V3 p, V3 n) const {
  V3 sum;
  for (const Lamp& l : lamps_[size_t(sector)]) {
    V3 d = l.position - p;
    float r = length(d), facing = dot(d, n) / std::max(r, 1e-4f);
    if (r >= l.radius || facing <= 0 || !reaches(l, sector, p)) continue;
    sum = sum + l.color * ((1 - r * r / (l.radius * l.radius)) * facing * kLampGain);
  }
  return sum;
}

std::vector<Lighting::Glow> Lighting::probe(int sector, V3 middle) const {
  std::vector<Glow> out;
  for (const Lamp& l : lamps_[size_t(sector)])
    if (length(l.position - middle) < l.radius && reaches(l, sector, middle)) out.push_back({l.position, l.color, l.radius});
  return out;
}

V3 Lighting::shine(const std::vector<Glow>& glows, V3 p, V3 n) {
  V3 sum;
  for (const Glow& l : glows) {
    V3 d = l.position - p;
    float r = length(d), facing = dot(d, n) / std::max(r, 1e-4f);
    if (r < l.radius && facing > 0) sum = sum + l.color * ((1 - r * r / (l.radius * l.radius)) * facing * kLampGain);
  }
  return sum;
}

Lighting::SurfaceHit Lighting::trace(int sector, V3 origin, V3 dir) const {
  for (int hop = 0; hop <= kBouncePortals; ++hop) {
    const Box& room = map_.sectors[size_t(sector)].box;
    float exit = 1e30f;
    int axis = 0;
    for (int i = 0; i < 3; ++i) {
      if (std::abs(dir[i]) < 1e-7f) continue;
      float t = ((dir[i] > 0 ? room.max[i] : room.min[i]) - origin[i]) / dir[i];
      if (t < exit) { exit = std::max(t, 0.0f); axis = i; }
    }
    V3 reach = dir * exit;
    float nearest = 1;
    int brush = -1, side = -1;
    along(sector, origin, reach, nearest, [&](int b) {
      int face = -1;
      float t = enters(map_.brushes[size_t(b)].solid, origin, reach, &face);
      if (t < nearest) {
        nearest = t;
        brush = b;
        side = face;
      }
      return false;
    });
    V3 at = origin + reach * nearest;
    if (nearest < 1) {
      int surface = side < 0 ? -1 : brushFaces_[size_t(brush)][size_t(side)];
      if (side >= 0 && surface < 0 && !skinsOf_.empty())
        for (int s : skinsOf_[size_t(brush)][size_t(side)]) {
          const Baked& skin = surfaces_[size_t(s)];
          bool in = true;
          for (size_t i = 0; i < skin.polygon.size() && in; ++i) {
            V3 a = skin.polygon[i], e = skin.polygon[(i + 1) % skin.polygon.size()] - a, c = cross(skin.normal, e);
            in = dot(c, at - a) * dot(c, skin.middle - a) >= -1e-5f;
          }
          if (in) { surface = s; break; }
        }
      return {surface, false, at};
    }
    // A room of our own under the sky still has its ground.
    if (sector == map_.sky.sector && (sector == map_.prototypeSector || axis != 2 || dir.z > 0)) return {-1, true, at};
    const Portal* open = nullptr;
    for (const Portal& p : map_.portals) {
      V3 d = at - p.frame.center;
      if (p.from == sector && p.axis == axis && p.maxSide == (dir[axis] > 0) &&
          std::abs(dot(d, p.frame.right)) < p.half && std::abs(dot(d, p.frame.up)) < p.half)
        open = &p;
    }
    if (!open) return {shell_[size_t(sector)][size_t(axis * 2 + (dir[axis] > 0))], false, at};
    origin = point(open->through, at);
    dir = direction(open->through, dir);
    sector = open->to;
  }
  return {};
}

V3 Lighting::sample(const Grid& g, float fu, float fv) {
  float x = std::clamp(fu, 0.0f, 1.0f) * float(g.w - 1), y = std::clamp(fv, 0.0f, 1.0f) * float(g.h - 1);
  int ix = std::min(int(x), g.w - 2), iy = std::min(int(y), g.h - 2);
  float a = x - float(ix), b = y - float(iy);
  auto at = [&](int i, int j) { return g.light[size_t(j * g.w + i)]; };
  return (at(ix, iy) * (1 - a) + at(ix + 1, iy) * a) * (1 - b) + (at(ix, iy + 1) * (1 - a) + at(ix + 1, iy + 1) * a) * b;
}

V3 Lighting::lightAt(const Baked& s, V3 p, bool withDirect) const {
  float fu = (dot(p, s.u) - s.u0) / s.sizeU, fv = (dot(p, s.v) - s.v0) / s.sizeV;
  V3 sum = sample(s.bounced, fu, fv);
  if (!s.own.light.empty()) sum = sum + sample(s.own, fu, fv);
  return withDirect ? sum + sample(s.direct, fu, fv) : sum;
}

V3 Lighting::total(int surface, V3 p) const {
  const Baked& s = surfaces_[size_t(surface)];
  return lightAt(s, p, true) + ambient(s.sector);
}

V3 Lighting::bouncedBelow(int sector, V3 p, V3 down) const {
  if (sector == map_.prototypeSector && !map_.relit) {  // the light baked in 1995 is all there is
    float b = map_.prototype->lightBelow(p, down);
    return {b, b, b};
  }
  SurfaceHit h = trace(sector, p, down);
  return h.surface < 0 ? V3{} : lightAt(surfaces_[size_t(h.surface)], h.position, false);
}

// Average light coming off whatever is visible from p, weighted by the cosine.
V3 Lighting::gather(const Baked& s, V3 p, uint32_t seed) const {
  float turn = hash01(seed), shift = hash01(seed * 31u + 7u);
  V3 sum;
  for (uint32_t i = 0; i < kRays; ++i) {
    float a = (float(i) + 0.5f) / kRays, b = radicalInverse(i) + turn;
    a += shift - std::floor(a + shift);
    float r = std::sqrt(a), angle = b * 6.283185307f, up = std::sqrt(std::max(1e-4f, 1 - a));
    V3 dir = normalize(s.u * (r * std::cos(angle)) + s.v * (r * std::sin(angle)) + s.normal * up);
    SurfaceHit h = trace(s.sector, p, dir);
    if (h.sky) sum = sum + map_.sky.light * (0.35f + 0.65f * std::max(dir.z, 0.0f));
    if (h.surface < 0) continue;
    const Baked& from = surfaces_[size_t(h.surface)];
    sum = sum + mul(from.reflect, lightAt(from, h.position, true));
  }
  return sum * (kReflect / kRays);
}

// Samples inside solids get their nearest neighbours' light. Otherwise their
// darkness would bleed out along the foot of every wall.
void Lighting::fillInvalid(Grid& g) {
  for (bool changed = true; changed;) {
    changed = false;
    std::vector<uint8_t> valid = g.valid;
    for (int y = 0; y < g.h; ++y)
      for (int x = 0; x < g.w; ++x) {
        if (g.valid[size_t(y * g.w + x)]) continue;
        V3 sum;
        int n = 0;
        for (int j = std::max(y - 1, 0); j <= std::min(y + 1, g.h - 1); ++j)
          for (int i = std::max(x - 1, 0); i <= std::min(x + 1, g.w - 1); ++i)
            if (g.valid[size_t(j * g.w + i)]) { sum = sum + g.light[size_t(j * g.w + i)]; ++n; }
        if (!n) continue;
        g.light[size_t(y * g.w + x)] = sum * (1.0f / float(n));
        valid[size_t(y * g.w + x)] = 1;
        changed = true;
      }
    g.valid = std::move(valid);
  }
}

void Lighting::bake() {
  auto start = std::chrono::steady_clock::now();
  if (!skins_.empty()) {
    skinsOf_.resize(map_.brushes.size());
    parallelFor(map_.brushes.size(), [&](size_t b) {
      const Solid& solid = map_.brushes[b].solid;
      skinsOf_[b].resize(solid.faces.size());
      for (int id : skins_) {
        const Baked& s = surfaces_[size_t(id)];
        if (s.sector != map_.brushes[b].sector) continue;
        for (size_t f = 0; f < solid.faces.size(); ++f)
          if (dot(solid.faces[f].n, s.normal) > 0.999f && std::abs(dot(solid.faces[f].n, s.middle) - solid.faces[f].d) < 0.02f)
            skinsOf_[b][f].push_back(id);
      }
    });
  }
  parallelFor(surfaces_.size(), [&](size_t i) {
    Baked& s = surfaces_[i];
    if (s.start) {
      s.own = s.direct;
      for (int y = 0; y < s.own.h; ++y)
        for (int x = 0; x < s.own.w; ++x)
          s.own.light[size_t(y * s.own.w + x)] =
              s.start(s.u * (s.u0 + float(x) / float(s.own.w - 1) * s.sizeU) +
                                  s.v * (s.v0 + float(y) / float(s.own.h - 1) * s.sizeV) + s.normal * dot(s.normal, s.middle));
    }
    Grid& g = s.direct;
    for (int y = 0; y < g.h; ++y)
      for (int x = 0; x < g.w; ++x) {
        // Four samples per luxel soften the stair-steps in shadow edges.
        V3 sum;
        int n = 0;
        for (float dy : {-.25f, .25f})
          for (float dx : {-.25f, .25f}) {
            V3 p = samplePoint(s, std::clamp((float(x) + dx) / float(g.w - 1), 0.0f, 1.0f),
                               std::clamp((float(y) + dy) / float(g.h - 1), 0.0f, 1.0f));
            if (buried(s.sector, p)) continue;
            sum = sum + direct(s.sector, p, s.normal);
            ++n;
          }
        g.valid[size_t(y * g.w + x)] = n > 0;
        if (n) g.light[size_t(y * g.w + x)] = sum * (1.0f / float(n));
      }
    fillInvalid(g);
  });

  // Bounced light is gathered on a coarser grid, then smoothed and spread to the
  // luxels, but never between two points that a wall separates.
  struct Coarse {
    int w{}, h{};
    std::vector<V3> points;
    std::vector<uint8_t> valid;
  };
  std::vector<Coarse> coarse(surfaces_.size());
  parallelFor(surfaces_.size(), [&](size_t i) {
    const Baked& s = surfaces_[i];
    Coarse& c = coarse[i];
    auto count = [&](float size) { return std::max(int(std::ceil(size / (options_.luxel * kBounceSpacing) - 1e-3f)) + 1, 2); };
    c.w = count(s.sizeU);
    c.h = count(s.sizeV);
    for (int y = 0; y < c.h; ++y)
      for (int x = 0; x < c.w; ++x) {
        c.points.push_back(samplePoint(s, float(x) / float(c.w - 1), float(y) / float(c.h - 1)));
        c.valid.push_back(!buried(s.sector, c.points.back()));
      }
  });
  for (int bounce = 0; bounce < options_.bounces; ++bounce) {
    std::vector<Grid> next(surfaces_.size());
    parallelFor(surfaces_.size(), [&](size_t i) {
      const Baked& s = surfaces_[i];
      const Coarse& c = coarse[i];
      std::vector<V3> rough(c.points.size()), smooth(c.points.size());
      for (size_t k = 0; k < rough.size(); ++k)
        if (c.valid[k]) rough[k] = gather(s, c.points[k], uint32_t(i) * 7919u + uint32_t(k));

      // Averages the samples in a window that p can see; false if there are none.
      auto blend = [&](const std::vector<V3>& from, V3 p, float cx, float cy, float radius, V3& out) {
        V3 sum;
        float total = 0;
        for (int y = std::max(int(std::ceil(cy - radius)), 0); y <= std::min(int(cy + radius), c.h - 1); ++y)
          for (int x = std::max(int(std::ceil(cx - radius)), 0); x <= std::min(int(cx + radius), c.w - 1); ++x) {
            size_t k = size_t(y * c.w + x);
            float w = (radius - std::abs(float(x) - cx)) * (radius - std::abs(float(y) - cy));
            if (w <= 1e-6f || !c.valid[k] || blocked(s.sector, p, c.points[k])) continue;
            sum = sum + from[k] * w;
            total += w;
          }
        if (total <= 0) return false;
        out = sum * (1 / total);
        return true;
      };
      for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
          size_t k = size_t(y * c.w + x);
          if (c.valid[k]) blend(rough, c.points[k], float(x), float(y), 2, smooth[k]);
        }
      Grid& g = next[i] = s.bounced;
      for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) {
          size_t k = size_t(y * g.w + x);
          float fu = float(x) / float(g.w - 1), fv = float(y) / float(g.h - 1);
          V3 p = samplePoint(s, fu, fv);
          float cx = fu * float(c.w - 1), cy = fv * float(c.h - 1);
          g.light[k] = {};
          g.valid[k] = !buried(s.sector, p) && (blend(smooth, p, cx, cy, 1, g.light[k]) || blend(smooth, p, cx, cy, 2, g.light[k]));
        }
      fillInvalid(g);
    });
    for (size_t i = 0; i < next.size(); ++i) surfaces_[i].bounced = std::move(next[i]);
  }

  height_ = shelfY_ + shelfHeight_;
  pixels_.assign(size_t(width_) * size_t(height_) * 4, 0);
  auto put = [&](int x, int y, V3 c) {
    // Too bright: scale all channels alike, so lamps do not wash out to white.
    float peak = std::max({c.x, c.y, c.z, 1.0f});
    uint8_t* p = &pixels_[size_t(y * width_ + x) * 4];
    for (int i = 0; i < 3; ++i) p[i] = uint8_t(std::max(c[i] / peak, 0.0f) * 255 + 0.5f);
    p[3] = 255;
  };
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x) put(x, y, {1, 1, 1});
  for (const Baked& s : surfaces_)
    for (int y = 0; y < s.direct.h; ++y)
      for (int x = 0; x < s.direct.w; ++x)
        {
        size_t k = size_t(y * s.direct.w + x);
        put(s.x + x, s.y + y, s.direct.light[k] + s.bounced.light[k] + ambient(s.sector) + (s.own.light.empty() ? V3{} : s.own.light[k]));
      }
  bakeSeconds_ = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace prey
