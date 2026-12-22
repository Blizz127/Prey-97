// .p98map loader. The format is documented in docs/P98MAP.md.
#pragma once
#include <cstdint>
#include <memory>
#include <istream>
#include <string>
#include <vector>

#include "blocks95.hpp"
#include "brush.hpp"

namespace prey {

struct Sector {
  std::string name, theme;
  Box box;
  V3 up{0, 0, 1};  // gravity pulls the other way; one direction per room
};
struct Portal {
  std::string name;
  int from{}, to{}, link{-1};
  PortalFrame frame;
  float half{1};
  int axis{};        // world axis of the normal: 0=x, 1=y, 2=z
  bool maxSide{};    // on the sector's max face for that axis
  M4 through;        // this room -> linked room
};
struct MirrorFloor {
  int sector{};
  float reflectivity{};
};
struct Light {
  int sector{};
  V3 position, color;
  float radius{};
};
struct Trigger {
  std::string name;
  int sector{};
  Box box;
};
struct DestructibleWall {
  std::string name;
  int sector{};
  Box box;
};
// Solid level geometry inside a sector.
struct Brush {
  int sector{};
  Solid solid;
  std::vector<std::string> materials;  // per face; "auto" follows the sector theme
};
struct CreatureSpawn {
  int sector{};
  V3 position;
  float patrolRadius{};
};
struct GuardSpawn {
  int sector{};
  V3 feet;
  float yaw{};
};
// A free-standing portal, open from both sides, that may drift and spin.
struct RipSpawn {
  std::string name, target;
  int sector{}, link{-1};
  V3 foot;            // middle of the bottom edge at time 0
  float yaw{}, half{1};
  V3 slide;           // drifts from foot to foot + slide and back
  float period{};     // seconds for a full round trip
  float spin{};       // radians per second about the room's up
};
// The 1995 map, ready to draw. It has its own textures, light and colours.
struct Prototype95 {
  static constexpr int kTextureSize = 64, kLightWidth = 1024;
  static constexpr float kUnits = 1024;  // map units to one of ours; keeps the huge map within depth range
  struct Vertex {
    V3 position, uvLayer;                  // uv in texels
    float lightX{}, lightY{};              // where this polygon's brightness blocks start
    float lightColumns{}, lightRows{};     // and how many there are
  };
  std::vector<Vertex> vertices;                             // triangles
  std::vector<std::vector<std::vector<uint8_t>>> textures;  // [texture][size]: palette indices
  int skyTexture{};
  std::vector<uint8_t> light;                               // RGBA8, kLightWidth x lightHeight, 0-31
  int lightHeight{};
  std::vector<uint8_t> colors;                              // RGBA8, 256 colours x 32 brightnesses
  Blocks95 blocks;                                          // what stops you, in map units
};

struct CameraPose { V3 eye, forward, right; };

struct Map {
  std::vector<RipSpawn> rips;
  std::vector<GuardSpawn> guards;
  std::vector<Sector> sectors;
  std::vector<Portal> portals;
  std::vector<MirrorFloor> mirrors;
  std::vector<Light> lights;
  std::vector<Trigger> triggers;
  std::vector<DestructibleWall> walls;
  std::vector<Brush> brushes;
  std::vector<CreatureSpawn> creatures;
  std::shared_ptr<const Prototype95> prototype;  // set: only this is drawn, and the player flies
  int spawnSector{-1};
  V3 spawnEye;
  float spawnYaw{}, spawnPitch{};

  int findSector(const std::string& name) const;
};

// Both throw std::runtime_error with "<source>:<line>: message".
Map parseMap(std::istream& in, const std::string& source);
Map loadMap(const std::string& path);

}  // namespace prey
