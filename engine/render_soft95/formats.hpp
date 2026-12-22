// [1995-verified] Loaders for the 1995 prototype: DEMO4.BSP (text map), DEMO4.BIN (baked
// light), MACT.WAD (textures, palette, colour map) and *.DMO (recorded cameras).
// The layouts were checked against the files and against how PREY.EXE reads them;
// docs/PROTOTYPE95.md says which fact comes from where.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct V { double x{}, y{}, z{}; };
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Poly {
  int id{};
  std::vector<int> v;
  std::string tex;
  V tu, tv, to;  // texture axes (64 long) and origin
};

// Palette indices. px is the full-size image, mips the smaller ones after it.
struct Tex {
  int w{}, h{};
  std::vector<unsigned char> px;
  std::vector<std::vector<unsigned char>> mips;
};

// Brightness every 16 texels, 0 dark to 255 bright.
struct Shade {
  double u0{}, u1{}, v0{}, v1{};  // covered texels, measured from the polygon's `to`
  int w{}, h{};
  std::vector<unsigned char> light;
};

// A plane of the BSP tree. No `back` means solid; `block` then says which list of walls it has.
struct Node95 { V normal; double d{}; int front{-1}, back{-1}, block{-1}; };

struct Bsp {
  V camera, normal;
  double angle{};
  std::vector<double> x, y, z;
  std::vector<Poly> polys;
  std::vector<Node95> nodes;  // the first is the root
};

struct Camera95 { V eye, right, down, forward; };

// The files are Y-up; everything downstream is Z-up. A rotation, so nothing is mirrored.
inline V zUp(V v) { return {v.x, -v.z, v.y}; }

inline std::vector<unsigned char> readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw std::runtime_error("cannot open " + path);
  return {std::istreambuf_iterator<char>(f), {}};
}

// Reads little-endian values and refuses to run past the end.
class Bytes {
 public:
  Bytes(const std::vector<unsigned char>& data, std::string name, size_t at = 0) : d_(data), name_(std::move(name)), at_(at) {}
  template <class T> T get() {
    T v;
    std::memcpy(&v, take(sizeof v), sizeof v);
    return v;
  }
  const unsigned char* take(size_t n) {
    if (at_ > d_.size() || n > d_.size() - at_) throw std::runtime_error(name_ + " is cut short");
    at_ += n;
    return d_.data() + at_ - n;
  }
  size_t count(size_t each) {  // a stored count of things that are `each` bytes long
    int32_t n = get<int32_t>();
    if (n < 0 || size_t(n) > (d_.size() - at_) / each) throw std::runtime_error(name_ + " has a bad count");
    return size_t(n);
  }
  bool atEnd() const { return at_ == d_.size(); }

 private:
  const std::vector<unsigned char>& d_;
  std::string name_;
  size_t at_;
};

struct Lump { uint32_t at{}, size{}, type{}; std::string name; };
inline std::vector<Lump> wadDirectory(const std::vector<unsigned char>& wad, const std::string& name) {
  Bytes head(wad, name);
  head.take(4);
  uint32_t n = head.get<uint32_t>(), dir = head.get<uint32_t>();
  Bytes in(wad, name, dir);
  std::vector<Lump> lumps;
  for (uint32_t i = 0; i < n; ++i) {
    Lump l;
    l.at = in.get<uint32_t>();
    l.size = in.get<uint32_t>();
    l.type = in.get<uint32_t>();
    const char* s = reinterpret_cast<const char*>(in.take(8));
    l.name.assign(s, std::find(s, s + 8, '\0'));
    if (l.at > wad.size() || l.size > wad.size() - l.at) throw std::runtime_error(name + ": lump " + l.name + " is outside the file");
    lumps.push_back(l);
  }
  return lumps;
}

// A texture lump: width and height (a byte each), the number of sizes and
// a flag (a byte each), the offset of each size (16 bits each), then the pixels.
inline std::map<std::string, Tex> loadWad(const std::string& path) {
  constexpr uint32_t kTextureLump = 0x0b;
  auto wad = readFile(path);
  std::map<std::string, Tex> out;
  for (const Lump& l : wadDirectory(wad, path)) {
    if (l.type != kTextureLump) continue;
    std::vector<unsigned char> lump(wad.begin() + l.at, wad.begin() + l.at + l.size);
    Bytes in(lump, path + ": " + l.name);
    Tex t;
    t.w = in.get<uint8_t>();
    t.h = in.get<uint8_t>();
    int levels = in.get<uint8_t>();
    in.get<uint8_t>();  // 2 in SKY1 and COOL1, otherwise 0; meaning unknown
    if (!t.w || !t.h || !levels || levels > 9) throw std::runtime_error(path + ": bad texture " + l.name);
    for (int i = 0; i < levels; ++i) {
      Bytes pixels(lump, path + ": " + l.name, in.get<uint16_t>());
      size_t n = size_t(std::max(t.w >> i, 1)) * size_t(std::max(t.h >> i, 1));
      const unsigned char* p = pixels.take(n);
      (i ? t.mips.emplace_back() : t.px).assign(p, p + n);
    }
    out[l.name] = std::move(t);
  }
  return out;
}

inline Bsp load(const std::string& p) {
  std::ifstream f(p);
  if (!f) throw std::runtime_error("cannot open " + p);
  Bsp b;
  std::vector<double> table[3];  // each vertex is a triple of indices into these
  std::vector<V> verts;
  size_t expected = 0, nodesExpected = 0;
  Node95* node = nullptr;
  enum { kNone, kX, kY, kZ, kVerts } mode = kNone;
  std::string line, k;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    if (!(s >> k)) continue;
    auto vec = [&](V& v) { if (!(s >> v.x >> v.y >> v.z)) throw std::runtime_error("bad " + k + " in " + p); };
    if (k == "xcomponents") { mode = kX; continue; }
    if (k == "ycomponents") { mode = kY; continue; }
    if (k == "zcomponents") { mode = kZ; continue; }
    if (k == "numverts") { s >> expected; mode = kVerts; continue; }
    if (mode != kNone && (k[0] == '-' || std::isdigit((unsigned char)k[0]))) {
      if (mode != kVerts) {
        table[mode - kX].push_back(std::stod(k));
        continue;
      }
      long i = std::stol(k), j = -1, n = -1;
      auto in = [](long a, const std::vector<double>& t) { return a >= 0 && size_t(a) < t.size(); };
      if (!(s >> j >> n) || !in(i, table[0]) || !in(j, table[1]) || !in(n, table[2])) throw std::runtime_error("bad vertex in " + p);
      verts.push_back(zUp({table[0][size_t(i)], table[1][size_t(j)], table[2][size_t(n)]}));
      continue;
    }
    mode = kNone;
    auto child = [&] {
      long i = -1;
      if (!(s >> i) || i < 0 || size_t(i) >= b.nodes.size()) throw std::runtime_error("bad BSP node in " + p);
      return int(i);
    };
    if (k == "numnodes") {
      if (!(s >> nodesExpected) || nodesExpected > 1000000) throw std::runtime_error("bad numnodes in " + p);
      b.nodes.resize(nodesExpected);
      continue;
    }
    if (k == "node") { node = &b.nodes[size_t(child())]; continue; }
    if (node && k == "A") {
      std::string B, C, D;
      if (!(s >> node->normal.x >> B >> node->normal.y >> C >> node->normal.z >> D >> node->d) || D != "D") throw std::runtime_error("bad plane in " + p);
      node->normal = zUp(node->normal);
      continue;
    }
    if (node && k == "outid") { s >> node->block; continue; }
    if (node && k == "front") { node->front = child(); continue; }
    if (node && k == "back") { node->back = child(); continue; }
    if (k == "viewpoint") vec(b.camera);
    else if (k == "viewnormal") vec(b.normal);
    else if (k == "viewangle") s >> b.angle;
    else if (k == "polygon") { b.polys.emplace_back(); s >> b.polys.back().id; }
    else if (b.polys.empty()) continue;
    else if (k == "verts") { int n; while (s >> n) b.polys.back().v.push_back(n); }
    else if (k == "tname") s >> b.polys.back().tex;
    else if (k == "tu") vec(b.polys.back().tu);
    else if (k == "tv") vec(b.polys.back().tv);
    else if (k == "to") vec(b.polys.back().to);
  }
  if (verts.empty() || verts.size() != expected) throw std::runtime_error("vertex list missing or short in " + p);
  for (V v : verts) { b.x.push_back(v.x); b.y.push_back(v.y); b.z.push_back(v.z); }
  b.camera = zUp(b.camera);
  b.normal = zUp(b.normal);
  for (Poly& q : b.polys) {
    q.tu = zUp(q.tu); q.tv = zUp(q.tv); q.to = zUp(q.to);
    for (int id : q.v) if (id < 0 || size_t(id) >= verts.size()) throw std::runtime_error("polygon vertex out of range in " + p);
  }
  return b;
}

struct Binary95 {
  std::vector<std::vector<int>> blocks;  // per solid block: the nodes whose planes are its walls
  std::map<int, Shade> shades;           // baked light by polygon number
};

// Visibility data comes first in the file and is skipped.
inline Binary95 loadBinary(const std::string& path) {
  auto data = readFile(path);
  Bytes in(data, path);
  int32_t cells = in.get<int32_t>(), lists = in.get<int32_t>();
  in.get<int32_t>();  // BSP nodes
  for (int32_t i = 0; i < cells; ++i) {
    in.take(in.count(24) * 24);                                     // corners
    for (size_t n = in.count(4); n; --n) in.take(in.count(4) * 4);  // faces
    in.take(in.count(1));                                           // visible cells, packed
    in.take(in.count(1));                                           // visible nodes, packed
  }
  Binary95 out;
  for (int32_t i = 0; i < lists; ++i) {
    auto& walls = out.blocks.emplace_back(in.count(4));
    for (int& node : walls) node = in.get<int32_t>();
  }
  for (size_t n = in.count(44); n; --n) {
    int id = in.get<int32_t>();
    Shade s;
    s.u0 = in.get<double>(); s.u1 = in.get<double>(); s.v0 = in.get<double>(); s.v1 = in.get<double>();
    s.w = in.get<int32_t>(); s.h = in.get<int32_t>();
    if (s.w < 2 || s.h < 2 || s.w > 4096 || s.h > 4096) throw std::runtime_error(path + ": bad light map size");
    const unsigned char* p = in.take(size_t(s.w) * size_t(s.h));
    s.light.assign(p, p + size_t(s.w) * size_t(s.h));
    out.shades[id] = std::move(s);
  }
  if (!in.atEnd()) throw std::runtime_error(path + " has unread data at the end");
  return out;
}

// One 152-byte camera per frame the program drew. The file does not hold the frame rate.
inline std::vector<Camera95> loadDemo(const std::string& path) {
  auto data = readFile(path);
  if (data.empty() || data.size() % 152) throw std::runtime_error(path + " is not a list of 152-byte cameras");
  std::vector<Camera95> out;
  for (size_t at = 0; at < data.size(); at += 152) {
    auto vec = [&](size_t offset) {
      Bytes in(data, path, at + offset);
      float x = in.get<float>(), y = in.get<float>(), z = in.get<float>();
      return zUp({x, y, z});
    };
    out.push_back({vec(0x60), vec(0x0c), vec(0x18), vec(0x24)});
  }
  return out;
}

// Where the map file says to start, held level: the program rolls the view until +Y is up.
inline Camera95 startCamera(const Bsp& b) {
  auto unit = [](V v) { double n = std::sqrt(dot(v, v)); return V{v.x / n, v.y / n, v.z / n}; };
  V f = unit(b.normal), r = unit({f.y, -f.x, 0});
  return {b.camera, r, {f.y * r.z - f.z * r.y, f.z * r.x - f.x * r.z, f.x * r.y - f.y * r.x}, f};
}

struct Prototype95Assets {
  Bsp bsp;
  std::map<std::string, Tex> textures;
  std::map<int, Shade> shades;
  std::vector<std::vector<int>> blocks;
  std::vector<unsigned char> palette;   // 256 RGB colours
  std::vector<unsigned char> colormap;  // 32 rows of 256: [brightness][colour] -> colour

  // Texel coordinates of a point on a polygon. The program moves each texture's origin to
  // the corner of its light map, so textures and light share these.
  void uv(const Poly& p, V at, double& u, double& v) const {
    V d = at - p.to;
    u = dot(d, p.tu) / 4096;
    v = dot(d, p.tv) / 4096;
    if (auto s = shades.find(p.id); s != shades.end()) { u -= s->second.u0; v -= s->second.v0; }
  }
};

// Each 16x16 block of texels has one brightness, a colour map row: the mean of its four
// corners. This is `blockshading = 1`, the setting in the shipped PREY.CFG.
inline int blockLight(const Shade& s, int u, int v) {
  const unsigned char* p = &s.light[size_t(v * s.w + u)];
  return (p[0] + p[1] + p[s.w] + p[s.w + 1]) >> 5;
}

// The program is 320 wide with a focal length of 159.8, a hair over 90 degrees.
constexpr double kFocal = 159.8 / 320;

// Where each texture size gives way to the next smaller one: full size up to 20,454 units
// deep, then again at every doubling.
inline double levelEnd(int level) { return 64 * 159.8 * double(2 << level); }

// The sky texel seen at x, y from the middle of the program's 320x200 picture. The added
// 130 bends the sky into a dome. The sign is dropped at the left edge of each line, not per
// pixel, and between every 64th pixel the texture runs straight.
inline void skyTexel(const Camera95& c, double x, double y, int& u, int& v) {
  auto at = [&](double px, double& su, double& sv) {
    V d{px * c.right.x + y * c.down.x + 159.8 * c.forward.x, px * c.right.y + y * c.down.y + 159.8 * c.forward.y, 0};
    d.z = std::abs(-160 * c.right.z + y * c.down.z + 159.8 * c.forward.z) + 130 + (px + 160) * c.right.z;
    double n = 400 / std::sqrt(dot(d, d));
    su = d.x * n;
    sv = -d.y * n;  // the file's z
  };
  double start = std::floor((x + 160) / 64) * 64 - 160, t = (x - start) / 64, u0, v0, u1, v1;
  at(start, u0, v0);
  at(start + 64, u1, v1);
  u = int(std::floor(u0 + (u1 - u0) * t)) & 63;
  v = int(std::floor(v0 + (v1 - v0) * t)) & 63;
}

inline Prototype95Assets loadPrototype95(const std::string& root) {
  Prototype95Assets a;
  const std::string wadPath = root + "/MACT.WAD";
  a.bsp = load(root + "/DEMO4.BSP");
  a.textures = loadWad(wadPath);
  Binary95 binary = loadBinary(root + "/DEMO4.BIN");
  a.shades = std::move(binary.shades);
  a.blocks = std::move(binary.blocks);
  for (const Node95& n : a.bsp.nodes)
    if (n.back < 0 && (n.block < 0 || size_t(n.block) >= a.blocks.size())) throw std::runtime_error("DEMO4: a solid has no block");
  for (const auto& walls : a.blocks)
    for (int n : walls)
      if (n < 0 || size_t(n) >= a.bsp.nodes.size()) throw std::runtime_error("DEMO4.BIN: a block has a bad wall");
  if (a.bsp.polys.size() != 2352) throw std::runtime_error("[1995-verified] DEMO4.BSP polygon count is not 2352");
  if (a.textures.size() != 98) throw std::runtime_error("[1995-verified] MACT.WAD texture count is not 98");
  for (const Poly& p : a.bsp.polys) {
    if (!a.shades.count(p.id)) throw std::runtime_error("DEMO4.BIN has no light for polygon " + std::to_string(p.id));
    if (!a.textures.count(p.tex)) throw std::runtime_error("MACT.WAD has no texture " + p.tex);
  }
  auto wad = readFile(wadPath);
  for (const Lump& l : wadDirectory(wad, wadPath)) {
    auto from = wad.begin() + l.at;
    if (l.name == "PAL") a.palette.assign(from, from + l.size);
    // A 6-byte header, 32 rows of 256, and 2 unused bytes.
    if (l.name == "COLORMAP" && l.size == 8200) a.colormap.assign(from + 6, from + 6 + 8192);
  }
  if (a.palette.size() != 768) throw std::runtime_error("[1995-verified] PAL lump is not 768 bytes");
  if (a.colormap.size() != 8192) throw std::runtime_error("[1995-verified] COLORMAP lump is not 8200 bytes");
  return a;
}
