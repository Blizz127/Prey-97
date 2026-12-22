// Light maps: ray-traced direct light plus gathered bounces, baked on the CPU
// when a map loads. Both follow portals, so a lit room spills into the next.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "../core/map.hpp"

namespace prey {

struct LightOptions {
  int bounces{3};
  float luxel{0.25f};  // spacing of light samples in metres
};

struct LightUv {
  float x{}, y{};  // in luxels of the atlas, not normalised
};

// A flat convex polygon that receives light. `normal` faces the lit side.
struct LightSurface {
  int sector{};
  std::vector<V3> polygon;
  V3 normal, reflect;  // reflect: how much of each colour bounces off
  std::function<V3(V3)> start;  // light it has from the start, by position
};

class Lighting {
 public:
  static constexpr LightUv kFullyLit{1.5f, 1.5f};  // for vertices that carry their own light

  Lighting(const Map& map, std::vector<V3> ambient, LightOptions options);

  // All surfaces must be added before bake(). The shell is the sector box.
  int addShell(LightSurface s, int axis, bool maxSide);
  int addBrushFace(LightSurface s, int brush, int face);
  int addOther(LightSurface s);  // receives light, but light rays do not see it
  int addSkin(LightSurface s);   // like addOther, but lies on brushes and bounces light for them
  LightUv uv(int surface, V3 p) const;
  void bake();

  // Light arriving straight from lamps, also through portals.
  V3 direct(int sector, V3 p, V3 n) const;
  // The same for a small thing with many normals: shadows are looked up once, for its middle.
  struct Glow {
    V3 position, color;
    float radius{};
  };
  std::vector<Glow> probe(int sector, V3 middle) const;
  static V3 shine(const std::vector<Glow>& glows, V3 p, V3 n);
  // Bounced light on the ground below p, a cheap stand-in for light in mid-air.
  V3 bouncedBelow(int sector, V3 p, V3 down = {0, 0, -1}) const;
  V3 ambient(int sector) const { return ambient_[size_t(sector)]; }

  int width() const { return width_; }
  int height() const { return height_; }
  const std::vector<uint8_t>& pixels() const { return pixels_; }  // RGBA8; 255 means 2x overbright
  V3 total(int surface, V3 p) const;                              // baked light at a point
  int luxels() const;
  float bakeSeconds() const { return bakeSeconds_; }

 private:
  struct Grid {
    int w{}, h{};
    std::vector<V3> light;
    std::vector<uint8_t> valid;
  };
  struct Baked : LightSurface {
    V3 u, v, middle;
    float u0{}, v0{}, sizeU{}, sizeV{};
    int x{}, y{};
    Grid direct, bounced, own;
  };
  // A lamp as seen from a sector, possibly through a chain of portals.
  struct Lamp {
    V3 position, color;
    float radius{};
    std::vector<int> path;
  };
  struct SurfaceHit {
    int surface{-1};
    bool sky{};
    V3 position;
  };

  // Brushes of a room in a tree of boxes. visit(brush) returns true to stop.
  struct Tree {
    struct Node { Box box; int left{-1}, first{}, count{}; };  // left < 0: a leaf
    std::vector<Node> nodes;
    std::vector<int> brushes;
  };
  void buildTree(int sector);
  template <class F> bool along(int sector, V3 a, V3 d, const float& limit, F&& visit) const;

  int add(LightSurface s);
  V3 samplePoint(const Baked& s, float fu, float fv) const;
  bool buried(int sector, V3 p) const;
  bool blocked(int sector, V3 a, V3 b) const;
  bool reaches(const Lamp& lamp, int sector, V3 from) const;
  SurfaceHit trace(int sector, V3 origin, V3 dir) const;
  V3 gather(const Baked& s, V3 p, uint32_t seed) const;
  static V3 sample(const Grid& g, float fu, float fv);
  static void fillInvalid(Grid& g);
  V3 lightAt(const Baked& s, V3 p, bool withDirect) const;

  const Map& map_;
  std::vector<V3> ambient_;
  LightOptions options_;
  std::vector<Baked> surfaces_;
  std::vector<std::array<int, 6>> shell_;
  std::vector<std::vector<int>> brushFaces_, brushesIn_;
  std::vector<Tree> trees_;
  std::vector<int> skins_;
  std::vector<std::vector<std::vector<int>>> skinsOf_;  // [brush][face]
  std::vector<std::vector<Lamp>> lamps_;
  int width_{512}, height_{}, shelfX_{}, shelfY_{}, shelfHeight_{};
  std::vector<uint8_t> pixels_;
  float bakeSeconds_{};
};

}  // namespace prey
