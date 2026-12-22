#include "map.hpp"

#include "sound.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace prey {
namespace {

// Surfaces the engine draws itself.
bool isStock(const std::string& m) {
  for (const char* s : {"panel", "floor", "ceiling", "organic", "crate", "trim", "plaster", "planks", "tiles", "dirt", "rug", "rock", "stone", "wood", "leather", "metal", "cloth", "checker", "corrugated", "hazard"})
    if (m == s) return true;
  return false;
}

struct LineReader {
  std::istringstream in;
  std::string where;

  [[noreturn]] void fail(const std::string& why) const { throw std::runtime_error(where + ": " + why); }
  std::string word(const char* what) {
    std::string s;
    if (!(in >> s)) fail(std::string("expected ") + what);
    return s;
  }
  std::string rest() {
    std::string s;
    std::getline(in >> std::ws, s);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.pop_back();
    return s;
  }
  float number(const char* what) {
    float f;
    if (!(in >> f) || !std::isfinite(f)) fail(std::string("expected number for ") + what);
    return f;
  }
  V3 vec(const char* what) {
    V3 v;
    v.x = number(what);
    v.y = number(what);
    v.z = number(what);
    return v;
  }
  Box box(const char* what) {
    Box b;
    b.min = vec(what);
    b.max = vec(what);
    for (int i = 0; i < 3; ++i)
      if (b.min[i] >= b.max[i]) fail(std::string(what) + " has min >= max");
    return b;
  }
  bool more() { return !(in >> std::ws).eof(); }
  void done() {
    if (more()) fail("unexpected trailing fields");
  }
};

bool inside(const Box& outer, V3 p) {
  for (int i = 0; i < 3; ++i)
    if (p[i] < outer.min[i] - 1e-3f || p[i] > outer.max[i] + 1e-3f) return false;
  return true;
}

// The index of the world axis v points along, or -1 if it is not +-1 on one axis.
int worldAxis(V3 v) {
  for (int i = 0; i < 3; ++i) {
    V3 unit;
    unit[i] = v[i] < 0 ? -1.0f : 1.0f;
    if (length(v - unit) < 1e-4f) return i;
  }
  return -1;
}

Portal readPortal(LineReader& r, const Map& map, int from, int to, std::string name) {
  Portal p;
  p.name = std::move(name);
  p.from = from;
  p.to = to;
  p.frame.center = r.vec("portal center");
  p.frame.right = r.vec("portal right");
  p.frame.up = r.vec("portal up");
  float flags = r.number("portal flags");
  if (flags != 0 && flags != 1) r.fail("portal flags must be 0, or 1 for no rim");
  p.plain = flags == 1;
  p.half = r.number("portal size") * 0.5f;
  if (p.half <= 0) r.fail("portal size must be positive");
  r.done();

  // Axis-aligned frames keep the player's box axis-aligned through any portal.
  int rightAxis = worldAxis(p.frame.right), upAxis = worldAxis(p.frame.up);
  if (rightAxis < 0 || upAxis < 0 || rightAxis == upAxis)
    r.fail("portal right and up must be perpendicular unit axes");
  p.frame.normal = cross(p.frame.right, p.frame.up);
  p.axis = 3 - rightAxis - upAxis;
  float n = p.frame.normal[p.axis];
  p.maxSide = n > 0;

  const Box& room = map.sectors[from].box;
  float face = p.maxSide ? room.max[p.axis] : room.min[p.axis];
  if (std::abs(face - p.frame.center[p.axis]) > 1e-3f)
    r.fail("portal must lie on the face its normal (right x up) points out of");
  V3 extent = (p.frame.right + p.frame.up) * p.half;
  if (!inside(room, p.frame.center + extent) || !inside(room, p.frame.center - extent))
    r.fail("portal aperture extends past the face");
  for (const Portal& q : map.portals) {
    if (q.from != from || q.axis != p.axis || q.maxSide != p.maxSide) continue;
    V3 d = p.frame.center - q.frame.center;
    float reach = p.half + q.half - 1e-3f;
    if (std::abs(d.x) < reach && std::abs(d.y) < reach && std::abs(d.z) < reach)
      r.fail("portal overlaps portal " + q.name);
  }
  return p;
}

// The nth portal X->Y pairs with the nth portal Y->X. Portals from a sector to
// itself pair up consecutively.
void linkPortals(Map& map, const std::string& source) {
  auto fail = [&](const Portal& p, const char* why) {
    throw std::runtime_error(source + ": portal " + p.name + ": " + why);
  };
  for (size_t i = 0; i < map.portals.size(); ++i) {
    Portal& a = map.portals[i];
    if (a.link >= 0) continue;
    for (size_t j = i + 1; j < map.portals.size() && a.link < 0; ++j) {
      Portal& b = map.portals[j];
      if (b.link >= 0 || b.from != a.to || b.to != a.from) continue;
      if (std::abs(a.half - b.half) > 1e-4f) fail(a, "linked portals differ in size");
      a.link = int(j);
      b.link = int(i);
      a.through = portalTransform(a.frame, b.frame);
      if (length(direction(a.through, map.sectors[a.from].up) - map.sectors[a.to].up) > 1e-3f)
        fail(a, "turns 'down' to a direction that is not the next room's gravity");
      b.through = portalTransform(b.frame, a.frame);
    }
    if (a.link < 0) fail(a, "has no return portal");
  }
}

void linkRips(Map& map, const std::string& source) {
  for (RipSpawn& p : map.rips) {
    auto fail = [&](const char* why) { throw std::runtime_error(source + ": rip " + p.name + ": " + why); };
    for (size_t i = 0; i < map.rips.size(); ++i)
      if (map.rips[i].name == p.target && map.rips[i].target == p.name && &map.rips[i] != &p) p.link = int(i);
    if (p.link < 0) fail("its target must be another rip that targets it back");
    if (std::abs(map.rips[size_t(p.link)].half - p.half) > 1e-4f) fail("linked rips differ in size");
    if (map.rips[size_t(p.link)].rings != p.rings) fail("either both linked rips have rings or neither");
    const Sector& s = map.sectors[size_t(p.sector)];
    if (std::abs(dot(p.slide, s.up)) > 1e-4f) fail("may not slide up or down");
    M4 stand = standingFrame(s.up);
    V3 side = direction(stand, {std::sin(p.yaw), -std::cos(p.yaw), 0}) * p.half;
    V3 turned = cross(s.up, side);
    for (V3 foot : {p.foot, p.foot + p.slide})
      for (V3 reach : {side, -side, p.spin != 0 ? turned : side, p.spin != 0 ? -turned : side})
        if (!inside(s.box, foot + reach) || !inside(s.box, foot + reach + s.up * (2 * p.half)))
          fail("reaches outside its sector");
  }
}

}  // namespace

float Prototype95::lightBelow(V3 p, V3 down) const {
  float nearest = 1e30f, light = 0;
  for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
    const Vertex *a = &vertices[i], *b = a + 1, *c = a + 2;
    V3 ab = b->position - a->position, ac = c->position - a->position, n = cross(ab, ac), from = p - a->position;
    float facing = -dot(n, down);
    if (facing <= 1e-9f) continue;
    float t = dot(n, from) / facing;
    if (t < 0 || t >= nearest) continue;
    V3 q = cross(down, from);
    float v = -dot(ac, q) / facing, w = dot(ab, q) / facing;  // the weights of b and c
    if (v < 0 || w < 0 || v + w > 1) continue;
    nearest = t;
    auto block = [&](float V3::*axis, float count) {
      float texel = a->uvLayer.*axis * (1 - v - w) + b->uvLayer.*axis * v + c->uvLayer.*axis * w;
      return std::clamp(int(texel) / 16, 0, int(count) - 1);
    };
    int x = int(a->lightX) + block(&V3::x, a->lightColumns), y = int(a->lightY) + block(&V3::y, a->lightRows);
    light = float(this->light[size_t(y * kLightWidth + x) * 4]) / 16;
  }
  return light;
}

int Map::findSector(const std::string& name) const {
  for (size_t i = 0; i < sectors.size(); ++i)
    if (sectors[i].name == name) return int(i);
  return -1;
}

int Map::findMaterial(const std::string& name) const {
  for (size_t i = 0; i < materials.size(); ++i)
    if (materials[i].name == name) return int(i);
  return -1;
}

Map parseMap(std::istream& in, const std::string& source, const Base95& base95) {
  Map map;
  Map base;
  bool versioned = false;
  std::string line;
  for (int number = 1; std::getline(in, line); ++number) {
    line.resize(std::min(line.size(), line.find('#')));
    LineReader r{std::istringstream(line), source + ":" + std::to_string(number)};
    if (!r.more()) continue;
    std::string kind = r.word("entity");

    auto sector = [&] {
      std::string name = r.word("sector name");
      int s = map.findSector(name);
      if (s < 0) r.fail("unknown sector " + name);
      return s;
    };
    auto surface = [&] {
      std::string m = r.word("material");
      if (m != "auto" && m != "none" && !isStock(m) && map.findMaterial(m) < 0) r.fail("unknown material " + m);
      return m;
    };
    auto sideOf = [&](const std::string& s) {
      if (s.size() != 2 || s[0] < 'x' || s[0] > 'z' || (s[1] != '-' && s[1] != '+')) r.fail("a side is one of x- x+ y- y+ z- z+, not " + s);
      return (s[0] - 'x') * 2 + (s[1] == '+');
    };
    auto group = [&] {
      std::string name = r.word("group");
      for (size_t i = 0; i < map.groups.size(); ++i)
        if (map.groups[i].name == name) return int(i);
      r.fail("unknown group " + name);
    };
    auto within = [&](int s, V3 p, const char* what) {
      if (!inside(map.sectors[s].box, p)) r.fail(std::string(what) + " is outside its sector");
    };

    if (kind == "version") {
      if (r.word("version") != "1") r.fail("unsupported version");
      versioned = true;
      continue;
    }
    if (!versioned) r.fail("first entity must be 'version 1'");

    if (kind == "base") {
      if (r.word("base map") != "demo4") r.fail("the only base map is demo4");
      if (!map.sectors.empty()) r.fail("base must come before every sector");
      if (!base95) r.fail("needs the original 1995 files; give their folder with --assets95=DIR");
      base = base95();
      map = base;
      map.spawnSector = -1;
    } else if (kind == "sector") {
      Sector s;
      s.name = r.word("sector name");
      if (map.findSector(s.name) >= 0) r.fail("duplicate sector " + s.name);
      s.theme = r.word("theme");
      if (s.theme != "green" && s.theme != "amber" && s.theme != "blue" && s.theme != "alien" && s.theme != "slate" && s.theme != "rust")
        r.fail("unknown theme " + s.theme);
      s.box = r.box("sector");
      map.sectors.push_back(s);
    } else if (kind == "portal") {
      std::string name = r.word("portal name");
      int from = sector(), to = sector();
      map.portals.push_back(readPortal(r, map, from, to, name));
    } else if (kind == "gravity") {
      int s = sector();
      V3 pull = r.vec("gravity direction");
      if (worldAxis(pull) < 0) r.fail("gravity must point along one world axis");
      map.sectors[s].up = -pull;
    } else if (kind == "mirror_floor") {
      MirrorFloor m;
      m.sector = sector();
      const Box& room = map.sectors[m.sector].box;
      V3 lo = r.vec("mirror corner");
      float x1 = r.number("mirror corner"), y1 = r.number("mirror corner");
      if (length(lo - room.min) > 1e-3f || std::abs(x1 - room.max.x) > 1e-3f ||
          std::abs(y1 - room.max.y) > 1e-3f)
        r.fail("mirror_floor must cover the whole sector floor");
      m.area = {lo, {x1, y1, lo.z}};
      m.reflectivity = r.number("reflectivity");
      if (m.reflectivity <= 0 || m.reflectivity > 1) r.fail("reflectivity must be in (0,1]");
      map.mirrors.push_back(m);
    } else if (kind == "polished") {
      MirrorFloor m;
      m.sector = sector();
      if (m.sector != map.prototypeSector) r.fail("polished is for the 1995 map; use mirror_floor");
      m.whole = false;
      m.area.min = r.vec("floor corner");
      m.area.max = {r.number("floor corner"), r.number("floor corner"), m.area.min.z};
      if (m.area.max.x <= m.area.min.x || m.area.max.y <= m.area.min.y) r.fail("the second corner must be the larger one");
      m.reflectivity = r.number("reflectivity");
      if (m.reflectivity <= 0 || m.reflectivity > 1) r.fail("reflectivity must be in (0,1]");
      map.mirrors.push_back(m);
    } else if (kind == "relight") {
      if (sector() != map.prototypeSector) r.fail("relight is for the 1995 map");
      map.relit = true;
      map.tint = r.vec("tint");
    } else if (kind == "reskin") {
      Reskin s;
      s.texture = r.word("1995 texture");
      if (!map.prototype || std::find(map.prototype->names.begin(), map.prototype->names.end(), s.texture) == map.prototype->names.end())
        r.fail("the 1995 map has no texture " + s.texture);
      s.file = r.word("picture file");
      if (s.file.find_first_of("/\\") != std::string::npos) r.fail("picture files are named without a folder");
      s.wide = r.number("tiles across");
      s.high = r.number("tiles down");
      if (r.more()) s.gain = r.number("gain");
      if (s.wide <= 0 || s.high <= 0 || s.gain <= 0) r.fail("sizes and gain must be positive");
      map.reskins.push_back(s);
    } else if (kind == "sky") {
      map.sky.sector = sector();
      map.sky.high = r.vec("sky color overhead");
      map.sky.low = r.vec("sky color at the horizon");
      map.sky.cloud = r.vec("cloud color");
      map.sky.light = r.vec("sky light");
    } else if (kind == "strip") {
      Strip s;
      s.sector = sector();
      s.from = r.vec("strip end");
      s.to = r.vec("strip end");
      s.out = normalize(r.vec("strip facing"));
      s.width = r.number("strip width");
      s.color = r.vec("strip color");
      s.radius = r.number("strip radius");
      within(s.sector, s.from, "strip");
      within(s.sector, s.to, "strip");
      V3 along = s.to - s.from;
      if (s.width <= 0 || s.radius <= 0 || length(along) < 0.05f) r.fail("strip needs a length, a width and a radius");
      if (length(s.out) < 0.5f || std::abs(dot(normalize(along), s.out)) > 0.05f) r.fail("strip must face away from its own length");
      // A row of lamps just in front, so that its shadows are soft along its length.
      int n = std::clamp(int(std::ceil(length(along) / 0.8f)), 1, 5);
      for (int i = 0; i < n; ++i) {
        V3 at = s.from + along * ((float(i) + 0.5f) / float(n)) + s.out * (s.width + 0.12f);
        within(s.sector, at, "strip");
        map.lights.push_back({s.sector, at, s.color * (1 / float(n)), s.radius});
      }
      map.strips.push_back(s);
    } else if (kind == "light") {
      Light l;
      l.sector = sector();
      l.position = r.vec("light position");
      within(l.sector, l.position, "light");
      l.color = r.vec("light color");
      l.radius = r.number("light radius");
      if (l.radius <= 0) r.fail("light radius must be positive");
      map.lights.push_back(l);
    } else if (kind == "spawn") {
      if (map.spawnSector >= 0) r.fail("duplicate spawn");
      map.spawnSector = sector();
      map.spawnEye = r.vec("spawn eye");
      within(map.spawnSector, map.spawnEye, "spawn");
      if (r.more()) map.spawnYaw = r.number("spawn yaw") * 0.01745329252f;
    } else if (kind == "trigger" || kind == "destructible_wall") {
      std::string first = r.word("name"), second = r.word("name");
      // trigger: <name> <sector>; destructible_wall: <sector> <name>
      bool trigger = kind == "trigger";
      const std::string& name = trigger ? first : second;
      const std::string& room = trigger ? second : first;
      int s = map.findSector(room);
      if (s < 0) r.fail("unknown sector " + room);
      Box b = r.box(kind.c_str());
      within(s, b.min, kind.c_str());
      within(s, b.max, kind.c_str());
      if (trigger) map.triggers.push_back({name, s, b});
      else {
        DestructibleWall w;
        w.name = name;
        w.sector = s;
        w.box = b;
        map.walls.push_back(w);
      }
    } else if (kind == "material") {
      Material m;
      m.name = r.word("material name");
      if (map.findMaterial(m.name) >= 0 || isStock(m.name) || m.name == "auto" || m.name == "none") r.fail("duplicate material " + m.name);
      m.file = r.word("picture file");
      if (m.file.find_first_of("/\\") != std::string::npos) r.fail("picture files are named without a folder");
      m.wide = r.number("metres across");
      m.high = r.number("metres down");
      m.gain = r.number("gain");
      if (m.wide < 0 || m.high < 0 || m.gain <= 0) r.fail("sizes must not be negative, gain must be positive");
      m.standIn = r.word("stand-in");
      if (!isStock(m.standIn)) r.fail("unknown stand-in " + m.standIn);
      m.tint = r.vec("stand-in color");
      map.materials.push_back(m);
    } else if (kind == "look") {
      Sector& s = map.sectors[size_t(sector())];
      s.wall = surface();
      s.floor = surface();
      s.ceiling = surface();
    } else if (kind == "box") {
      Brush b;
      b.sector = sector();
      Box box = r.box("box");
      std::string all = surface();
      b.solid = makeSolid(box);
      b.materials.assign(b.solid.faces.size(), all);
      while (r.more()) {  // x- x+ y- y+ z- z+ and a material
        std::string side = r.word("side");
        int at = sideOf(side);
        std::string m = surface();
        for (size_t f = 0; f < b.solid.faces.size(); ++f)
          if (b.solid.faces[f].n[at / 2] * (at % 2 ? 1.0f : -1.0f) > 0.5f) b.materials[f] = m;
      }
      if (!overlaps(b.solid.bounds, map.sectors[size_t(b.sector)].box)) r.fail("box is outside its sector");
      map.brushes.push_back(std::move(b));
    } else if (kind == "breakable") {
      DestructibleWall w;
      w.sector = sector();
      w.name = r.word("name");
      for (const DestructibleWall& o : map.walls)
        if (o.name == w.name) r.fail("duplicate breakable " + w.name);
      w.box = r.box("breakable");
      within(w.sector, w.box.min, "breakable");
      within(w.sector, w.box.max, "breakable");
      w.material = surface();
      w.health = int(r.number("shots it takes"));
      w.pieces = surface();
      while (r.more()) {
        std::string side = r.word("side");
        if (side == "blast") w.blast = r.number("blast radius");
        else if (side == "hard") w.hard = true;
        else w.sides[size_t(sideOf(side))] = surface();
      }
      if (w.health < 1 || w.blast < 0) r.fail("a breakable takes one shot or more");
      if (w.pieces == "none" || w.pieces == "auto") r.fail("pieces need a material");
      map.walls.push_back(w);
    } else if (kind == "prop") {
      Prop p;
      p.sector = sector();
      p.model = r.word("model");
      if (p.model.find_first_of("/\\.") != std::string::npos) r.fail("models are named without folder and ending");
      p.foot = r.vec("prop foot");
      p.yaw = r.number("prop yaw") * 0.01745329252f;
      within(p.sector, p.foot, "prop");
      if (r.more()) {
        std::string with = r.word("breakable");
        for (size_t i = 0; i < map.walls.size(); ++i)
          if (map.walls[i].name == with) p.wall = int(i);
        if (p.wall < 0) r.fail("unknown breakable " + with);
      }
      map.props.push_back(p);
    } else if (kind == "door") {
      Door d;
      d.sector = sector();
      d.name = r.word("door name");
      d.box = r.box("door");
      d.hinge = {r.number("hinge x"), r.number("hinge y"), d.box.min.z};
      std::string way = r.word("left or right");
      if (way != "left" && way != "right") r.fail("a door opens left or right");
      d.leftwards = way == "left";
      d.material = surface();
      within(d.sector, d.box.min, "door");
      within(d.sector, d.box.max, "door");
      map.doors.push_back(d);
    } else if (kind == "exit") {
      Exit e;
      e.sector = sector();
      e.box = r.box("exit");
      e.map = r.word("map");
      if (e.map.find_first_of("/\\.") != std::string::npos) r.fail("maps are named without folder and ending");
      map.exits.push_back(e);
    } else if (kind == "brush") {
      Brush b;
      b.sector = sector();
      std::vector<Plane> faces;
      while (r.more()) {
        Plane p;
        p.n = r.vec("brush normal");
        float len = length(p.n);
        if (std::abs(len - 1) > 1e-2f) r.fail("brush normal must have unit length");
        p.n = p.n * (1 / len);
        p.d = r.number("brush distance");
        faces.push_back(p);
        b.materials.push_back(surface());
      }
      try {
        b.solid = makeSolid(std::move(faces));
      } catch (const std::runtime_error& e) {
        r.fail(e.what());
      }
      if (!overlaps(b.solid.bounds, map.sectors[b.sector].box)) r.fail("brush is outside its sector");
      map.brushes.push_back(std::move(b));
    } else if (kind == "rip") {
      RipSpawn p;
      p.name = r.word("rip name");
      p.target = r.word("target rip");
      p.sector = sector();
      p.foot = r.vec("rip foot");
      p.yaw = r.number("rip yaw") * 0.01745329252f;
      p.half = r.number("rip size") * 0.5f;
      if (p.half < 1) r.fail("rip size must be at least 2, or the player's eye passes over it");
      for (const RipSpawn& q : map.rips)
        if (q.name == p.name) r.fail("duplicate rip " + p.name);
      map.rips.push_back(p);
    } else if (kind == "rip_rings") {
      std::string name = r.word("rip name");
      RipSpawn* p = nullptr;
      for (RipSpawn& q : map.rips)
        if (q.name == name) p = &q;
      if (!p) r.fail("unknown rip " + name);
      p->rings = true;
    } else if (kind == "rip_motion") {
      std::string name = r.word("rip name");
      RipSpawn* p = nullptr;
      for (RipSpawn& q : map.rips)
        if (q.name == name) p = &q;
      if (!p) r.fail("unknown rip " + name);
      p->slide = r.vec("rip slide");
      p->period = r.number("rip period");
      p->spin = r.number("rip spin") * 0.01745329252f;
      if (length(p->slide) > 0 && p->period < 0.5f) r.fail("a sliding rip needs a period of at least 0.5 s");
    } else if (kind == "guard") {
      GuardSpawn g;
      g.sector = sector();
      g.feet = r.vec("guard feet");
      g.yaw = r.number("guard yaw") * 0.01745329252f;
      within(g.sector, g.feet, "guard");
      if (r.more()) g.group = group();
      map.guards.push_back(g);
    } else if (kind == "beast" || kind == "group") {
      if (kind == "group") {
        Group g;
        g.name = r.word("group name");
        if (r.more()) {
          if (r.word("waits") != "waits") r.fail("a group can only be told that it waits");
          g.waits = true;
        }
        map.groups.push_back(g);
      } else {
        GuardSpawn g;
        g.sector = sector();
        g.feet = r.vec("beast feet");
        g.yaw = r.number("beast yaw") * 0.01745329252f;
        g.beast = true;
        within(g.sector, g.feet, "beast");
        if (r.more()) g.group = group();
        map.guards.push_back(g);
      }
    } else if (kind == "item") {
      Item t;
      t.sector = sector();
      t.name = r.word("item name");
      std::string k = r.word("item kind");
      if (k != "revolver" && k != "blaster" && k != "crowbar" && k != "wrench" && k != "thing") r.fail("an item is a revolver, blaster, crowbar, wrench or thing");
      t.kind = k == "revolver" ? Item::kRevolver : k == "blaster" ? Item::kBlaster : k == "crowbar" ? Item::kCrowbar : k == "wrench" ? Item::kWrench : Item::kThing;
      t.foot = r.vec("item place");
      t.yaw = r.number("item yaw") * 0.01745329252f;
      t.model = r.word("item model");
      within(t.sector, t.foot, "item");
      map.items.push_back(t);
    } else if (kind == "switch") {
      Switch w;
      w.sector = sector();
      w.name = r.word("switch name");
      w.box = r.box("switch");
      while (r.more()) {
        std::string word = r.word("needs, again or quiet");
        if (word == "needs") w.needs = r.word("item");
        else if (word == "again") w.again = true;
        else if (word == "quiet") w.quiet = true;
        else r.fail("a switch can have 'needs ITEM', 'again' and 'quiet'");
      }
      map.switches.push_back(w);
    } else if (kind == "health") {
      HealthStation h;
      h.sector = sector();
      h.position = r.vec("station middle");
      h.out = normalize(r.vec("station facing"));
      within(h.sector, h.position, "health station");
      map.stations.push_back(h);
    } else if (kind == "fire") {
      Fire f;
      f.sector = sector();
      f.foot = r.vec("fire foot");
      f.size = r.number("fire size");
      if (f.size <= 0) r.fail("fire needs a size");
      within(f.sector, f.foot, "fire");
      map.fires.push_back(f);
      Light l{f.sector, f.foot + V3{0, 0, f.size * 0.8f}, V3{1.5f, .62f, .2f} * std::min(f.size, 1.6f), 5 + 4 * f.size};
      within(l.sector, l.position, "fire");
      map.lights.push_back(l);
    } else if (kind == "body") {
      Corpse c;
      c.sector = sector();
      c.feet = r.vec("body's feet");
      c.yaw = r.number("body yaw") * 0.01745329252f;
      c.model = r.more() ? r.word("model") : "mechanic";
      within(c.sector, c.feet, "body");
      map.corpses.push_back(c);
    } else if (kind == "person") {
      PersonSpawn p;
      p.sector = sector();
      p.name = r.word("person's name");
      p.feet = r.vec("person's feet");
      p.yaw = r.number("person's yaw") * 0.01745329252f;
      p.model = r.word("model");
      while (r.more()) {
        std::string word = r.word("waits or thing");
        if (word == "waits") p.waits = true;
        else if (word == "thing") p.thing = true;
        else r.fail("a person can only be told that they wait, or that they are a thing");
      }
      within(p.sector, p.feet, "person");
      map.people.push_back(p);
    } else if (kind == "unarmed") {
      map.unarmed = true;
      if (r.more()) {
        if (r.word("nothing") != "nothing") r.fail("unarmed can only be followed by 'nothing'");
        map.emptyHanded = true;
      }
    } else if (kind == "lock") {
      std::string name = r.word("door");
      bool found = false;
      for (Door& d : map.doors)
        if (d.name == name) {
          d.locked = found = true;
          if (r.more()) d.key = r.word("item");
        }
      if (!found) r.fail("unknown door " + name);
    } else if (kind == "on") {
      Script s;
      s.event = r.word("event");
      if (s.event == "broken" || s.event == "dead" || s.event == "arrived" || s.event == "tried" || s.event == "bounced") s.event += " " + r.word("name");
      s.action = r.word("action");
      if (s.action == "unless") {  // an event of one word, or the name of something broken
        s.unless = r.word("event");
        s.action = r.word("action");
      }
      auto must = [&](bool known, const char* what) {
        if (!known) r.fail(std::string("unknown ") + what + " " + s.a);
      };
      if (s.action == "open" || s.action == "shut" || s.action == "lock" || s.action == "unlock") {
        s.a = r.word("door");
        must(std::any_of(map.doors.begin(), map.doors.end(), [&](const Door& d) { return d.name == s.a; }), "door");
      } else if (s.action == "bring") {
        s.a = r.word("group");
        must(std::any_of(map.groups.begin(), map.groups.end(), [&](const Group& g) { return g.name == s.a; }), "group");
      } else if (s.action == "break") {
        s.a = r.word("breakable");
        must(std::any_of(map.walls.begin(), map.walls.end(), [&](const DestructibleWall& w) { return w.name == s.a; }), "breakable");
        s.position = r.vec("way the pieces fly");
      } else if (s.action == "blast") {
        s.sector = sector();
        s.position = r.vec("blast middle");
        s.number = r.number("blast radius");
      } else if (s.action == "speak" || s.action == "aside") {
        s.a = r.word("line's name");
        s.who = r.word("who speaks");
        s.b = r.rest();
        if (s.b.starts_with("rec=")) {  // said in a recording that may be there
          size_t end = s.b.find(' ');
          s.recording = s.b.substr(4, end == std::string::npos ? end : end - 4);
          s.b = end == std::string::npos ? "" : s.b.substr(end + 1);
        }
        for (const std::string& name : {s.a, s.recording})
          if (name.find_first_of("/\\.") != std::string::npos) r.fail("a line's name is not a path");
        if (s.b.empty()) r.fail("expected the words");
      } else if (s.action == "text") {
        s.b = r.rest();
        if (s.b.empty()) r.fail("expected a text");
      } else if (s.action == "after") {
        s.number = r.number("seconds");
        s.a = r.word("event");
      } else if (s.action == "leave") {
        s.a = r.word("map");
      } else if (s.action == "say") {
        s.a = r.word("moment");
        must(std::find(kCueNames.begin(), kCueNames.end(), s.a) != kCueNames.end(), "moment");
      } else if (s.action == "camera") {
        // sector, seconds, from where, looking where; and if it moves, to where, looking where.
        s.sector = sector();
        s.number = r.number("seconds");
        if (!(s.number > 0 && s.number <= 30)) r.fail("a shot lasts up to 30 seconds");
        auto look = [&](V3& out) {
          std::streampos back = r.in.tellg();
          if (r.word("where to look") != "at") {
            r.in.seekg(back);
            out = r.vec("where to look");
            return;
          }
          std::string who = r.word("whom to look at");
          s.follow = -2;
          for (size_t i = 0; i < map.people.size(); ++i)
            if (map.people[i].name == who) s.follow = int(i);
          if (s.follow == -2 && who != "talon") r.fail("unknown person " + who);
        };
        s.position = r.vec("the camera");
        look(s.look);
        s.position2 = s.position;
        s.look2 = s.look;
        if (r.more()) {
          s.position2 = r.vec("the camera's second place");
          look(s.look2);
        }
        within(s.sector, s.position, "the camera");
        within(s.sector, s.position2, "the camera");
      } else if (s.action == "stand") {
        s.sector = sector();
        s.position = r.vec("the player's feet");
        s.number = r.number("yaw") * 0.01745329252f;
        within(s.sector, s.position, "the player");
      } else if (s.action == "gas") {
        s.sector = sector();
        s.a = r.word("fills or clears");
        if (s.a != "fills" && s.a != "clears") r.fail("gas fills or clears a room");
      } else if (s.action == "give") {
        s.a = r.word("item");
      } else if (s.action == "sound") {
        s.a = r.word("sound");
        must(std::find(kSoundNames.begin(), kSoundNames.end(), s.a) != kSoundNames.end(), "sound");
        s.sector = sector();
        s.position = r.vec("where the sound is");
      } else if (s.action == "shoot") {  // a person shoots at another, or at a place
        s.a = r.word("person");
        auto who = std::find_if(map.people.begin(), map.people.end(), [&](const PersonSpawn& p) { return p.name == s.a; });
        must(who != map.people.end(), "person");
        s.position = r.vec("what to shoot at");
      } else if (s.action == "dark" || s.action == "wake" || s.action == "spare") {
        // Nothing more to say about these.
      } else if (s.action == "gone" || s.action == "glide" || s.action == "place" || s.action == "run" || s.action == "fall" || s.action == "taken") {
        s.a = r.word("person");
        auto who = std::find_if(map.people.begin(), map.people.end(), [&](const PersonSpawn& p) { return p.name == s.a; });
        must(who != map.people.end(), "person");
        if (s.action == "glide" || s.action == "place") {
          s.position = r.vec("where to");
          s.number = r.number(s.action == "glide" ? "seconds" : "yaw");
          within(who->sector, s.position, "the way");
        }
        if (s.action == "run") {
          s.position = r.vec("where to");
          within(who->sector, s.position, "where the person runs");
        }
      } else {
        r.fail("unknown action " + s.action);
      }
      map.scripts.push_back(s);
    } else if (kind == "creature") {
      CreatureSpawn c;
      c.sector = sector();
      c.position = r.vec("creature position");
      c.patrolRadius = r.number("patrol radius");
      float reach = c.patrolRadius + 0.9f;
      within(c.sector, c.position - V3{reach, reach, 0}, "creature patrol");
      within(c.sector, c.position + V3{reach, reach, 0}, "creature patrol");
      map.creatures.push_back(c);
    } else {
      r.fail("unknown entity " + kind);
    }
    r.done();
  }
  if (map.spawnSector < 0 && base.spawnSector >= 0) {
    map.spawnSector = base.spawnSector;
    map.spawnEye = base.spawnEye;
    map.spawnYaw = base.spawnYaw;
  }
  if (map.spawnSector < 0) throw std::runtime_error(source + ": map has no spawn");
  for (const Brush& b : map.brushes)
    if (b.sector == map.spawnSector && penetrates(b.solid, {}, map.spawnEye, 0))
      throw std::runtime_error(source + ": spawn is inside a brush");
  if (map.sectors[map.spawnSector].up.z < 0.5f) throw std::runtime_error(source + ": spawn room needs ordinary gravity");
  linkPortals(map, source);
  linkRips(map, source);
  return map;
}

Map loadMap(const std::string& path, const Base95& base95) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open map " + path);
  return parseMap(f, path, base95);
}

}  // namespace prey
