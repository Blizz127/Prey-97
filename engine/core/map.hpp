// .p98map loader. The format is documented in docs/P98MAP.md.
#pragma once
#include <istream>
#include <string>
#include <vector>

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
struct PrototypeVertex { V3 position, uvLayer, color; };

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
  std::vector<PrototypeVertex> prototypeVertices;
  bool prototypeOnly{};
  int spawnSector{-1};
  V3 spawnEye;
  float spawnYaw{}, spawnPitch{};

  int findSector(const std::string& name) const;
};

// Both throw std::runtime_error with "<source>:<line>: message".
Map parseMap(std::istream& in, const std::string& source);
Map loadMap(const std::string& path);

}  // namespace prey
