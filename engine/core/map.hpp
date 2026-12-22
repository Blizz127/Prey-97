// .p98map loader. The format is documented in docs/P98MAP.md.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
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
  std::string wall{}, floor{}, ceiling{};  // materials; empty: as the theme has it
};
struct Portal {
  std::string name;
  int from{}, to{}, link{-1};
  PortalFrame frame;
  float half{1};
  int axis{};        // world axis of the normal: 0=x, 1=y, 2=z
  bool maxSide{};    // on the sector's max face for that axis
  bool plain{};      // without a glowing rim, for ordinary doorways
  M4 through;        // this room -> linked room
};
struct MirrorFloor {
  int sector{};
  float reflectivity{};
  Box area;      // flat: the part of the floor that reflects
  bool whole{true};  // all of the room's own floor, rather than polygons of the 1995 map
};
// A glowing tube or panel on a wall, with the light it gives.
struct Strip {
  int sector{};
  V3 from, to, out;  // out: away from the wall
  float width{};
  V3 color;
  float radius{};
};
// Clouds around a room that is open to them. Colours as seen; `light` is what they shed.
struct Sky {
  int sector{-1};
  V3 high, low, cloud, light;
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
  std::string material{"crate"};  // "none": the props that go with it are what is seen
  std::string pieces;             // material of what is left of it; empty: its own
  int health{3};                  // shots it takes
  float blast{};                  // explodes this far around when it breaks
  bool hard{};                    // bolts of the energy gun bounce off; bullets and blows do not
  std::array<std::string, 6> sides{};  // x- x+ y- y+ z- z+ where they differ
};
// A surface for levels of our own: a picture of 1998, or a drawn stand-in without the files.
struct Material {
  std::string name, file;  // file "-": only the stand-in
  float wide{}, high{};    // metres that one picture covers; 0: fitted to every face
  float gain{1};
  std::string standIn;
  V3 tint;                 // of the stand-in
};
// A model that stands in a room.
struct Prop {
  int sector{};
  std::string model;
  V3 foot;
  float yaw{};
  int wall{-1};  // gone when this breaks
};
// Turns a quarter about a vertical edge.
struct Door {
  std::string name;
  int sector{};
  Box box;       // closed
  V3 hinge;
  bool leftwards{};  // counter-clockwise from above when it opens
  std::string material;
  bool locked{};
  std::string key;  // item that opens it
};
// Walking in here ends the level.
struct Exit {
  int sector{};
  Box box;
  std::string map;
};
// Solid level geometry inside a sector.
struct Brush {
  int sector{};
  Solid solid;
  std::vector<std::string> materials;  // per face; "auto" follows the sector theme, "none" is not drawn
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
  bool beast{};
  int group{-1};  // see Map::groups
};
// Enemies that belong together. Those that wait are not there until something brings them.
struct Group {
  std::string name;
  bool waits{};
};
// Lies about until the player touches it.
struct Item {
  std::string name;
  enum Kind { kRevolver, kBlaster, kCrowbar, kWrench, kThing } kind{};  // kThing: only carried, such as a key
  int sector{};
  V3 foot;
  float yaw{};
  std::string model;
};
// Something to use: a button, a bus. Seen only if a box or prop stands there too.
struct Switch {
  std::string name;
  int sector{};
  Box box;
  std::string needs;   // an item
  bool again{};        // works more than once
  bool quiet{};        // does not click: something to look at, or to make a remark about
};
// Heals whoever uses it until it is empty.
struct HealthStation {
  int sector{};
  V3 position, out;
};
// Somebody who was too late.
struct Corpse {
  int sector{};
  V3 feet;
  float yaw{};
  std::string model;
};
// Somebody whom the events of the level direct. Nobody can hurt them, and they hurt nobody.
struct PersonSpawn {
  int sector{};
  std::string name, model;
  V3 feet;
  float yaw{};
  bool waits{};  // not there until told to run
  bool thing{};  // a machine: drawn as it is, without joints or steps
};
struct Fire {
  int sector{};
  V3 foot;
  float size{};
};
// When `event` happens, do something. Events are the names of triggers, switches, items and
// timers, "start", "broken X" and "dead GROUP".
struct Script {
  std::string event, action, a, b;  // what a and b mean depends on the action
  std::string unless;  // not if this event has happened already
  std::string who, recording;  // of a spoken line
  // A camera's way: from the first place to the second, looking at a point or, with these set,
  // at a person (their number), or at the player (-2).
  V3 look, position2, look2;
  int follow{-1};
  int sector{};
  V3 position;
  float number{};
};
// A free-standing portal that may drift and spin. It is open from one side only: yaw is the way
// one walks into it.
struct RipSpawn {
  std::string name, target;
  int sector{}, link{-1};
  V3 foot;            // middle of the bottom edge at time 0
  float yaw{}, half{1};
  V3 slide;           // drifts from foot to foot + slide and back
  float period{};     // seconds for a full round trip
  float spin{};       // radians per second about the room's up
  bool rings{};       // round, inside three turning rings
};
// The 1995 map, ready to draw. It has its own textures, light and colours.
struct Prototype95 {
  static constexpr int kTextureSize = 64, kLightWidth = 1024;
  // Map units to one of ours. As the 1995 program: 1024, which only keeps numbers handy. As
  // the ground for the 1997-98 game: 6000, which makes the program's body (eye 10,200 units
  // above the ground) exactly as tall as ours.
  static constexpr float kExactUnits = 1024, kGameUnits = 6000;
  float units{kExactUnits};
  struct Vertex {
    V3 position, uvLayer;                  // uv in texels
    float lightX{}, lightY{};              // where this polygon's brightness blocks start
    float lightColumns{}, lightRows{};     // and how many there are
  };
  std::vector<Vertex> vertices;                             // triangles
  struct Polygon { int first{}, count{}; };                 // its vertices: a fan of triangles
  std::vector<Polygon> polygons;
  std::vector<std::vector<std::vector<uint8_t>>> textures;  // [texture][size]: palette indices
  std::vector<std::string> names;                           // of the textures
  int skyTexture{};
  std::vector<uint8_t> light;                               // RGBA8, kLightWidth x lightHeight, 0-31
  int lightHeight{};
  std::vector<uint8_t> colors;                              // RGBA8, 256 colours x 32 brightnesses
  Blocks95 blocks;                                          // what stops you, in map units

  // Brightness of the ground under a point: 1 leaves colours alone. 0 where there is only sky.
  float lightBelow(V3 p, V3 down) const;
};

// A picture file that takes the place of a texture of the 1995 map.
struct Reskin {
  std::string texture, file;
  float wide{1}, high{1};  // how many of the old tiles one picture covers
  float gain{1};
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
  std::vector<Material> materials;
  std::vector<Prop> props;
  std::vector<Door> doors;
  std::vector<Exit> exits;
  std::vector<Group> groups;
  std::vector<Item> items;
  std::vector<Switch> switches;
  std::vector<HealthStation> stations;
  std::vector<Fire> fires;
  std::vector<Corpse> corpses;
  std::vector<PersonSpawn> people;
  std::vector<Script> scripts;
  bool unarmed{};  // the player starts with nothing but a wrench
  bool emptyHanded{};  // and not even that
  std::shared_ptr<const Prototype95> prototype;  // the 1995 map, if this one contains it
  int prototypeSector{-1};                       // which room it is
  // The 1995 map in the manner of 1998: smooth textures and coloured light. `tint` multiplies
  // the light that was baked in 1995.
  bool relit{};
  V3 tint;
  std::vector<Strip> strips;
  std::vector<Reskin> reskins;
  std::string pictures;  // folder they are in; empty if there is none
  std::string models;    // folder of the game's models
  Sky sky;
  bool exact95{};                                // nothing but the 1995 game, with its own movement
  int spawnSector{-1};
  V3 spawnEye;
  float spawnYaw{}, spawnPitch{};

  int findSector(const std::string& name) const;
  int findMaterial(const std::string& name) const;
};

// Both throw std::runtime_error with "<source>:<line>: message".
// `base95` supplies the room that the line "base demo4" asks for.
using Base95 = std::function<Map()>;
Map parseMap(std::istream& in, const std::string& source, const Base95& base95 = {});
Map loadMap(const std::string& path, const Base95& base95 = {});

}  // namespace prey
