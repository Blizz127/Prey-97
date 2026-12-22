// CPU-side scene construction: rooms with light maps, portal masks, the
// creature mesh and the procedural 64x64 textures. No GPU dependency.
#pragma once
#include <cstdint>
#include <vector>

#include "../core/world.hpp"
#include "lightmap.hpp"

namespace prey {

struct Vertex {
  V3 position, uvLayer, color;
  LightUv light{Lighting::kFullyLit};
};
static_assert(sizeof(Vertex) == 44);

struct Range {
  uint32_t first{}, count{};
};

struct SceneGeometry {
  Lighting lighting;  // refers to the map, which must outlive it
  std::vector<Vertex> vertices;
  std::vector<Range> rooms;        // per sector: walls, ceiling, and the floor unless mirrored
  std::vector<Range> mirrorFloors; // per mirror; doubles as its stencil mask
  std::vector<Range> walls;        // per destructible wall
  std::vector<Range> portalMasks;  // per portal
  Range fullscreen;                // clip-space triangle at far depth
};

SceneGeometry buildScene(const Map& map, LightOptions options = {});

// Appends the animated, Gouraud-lit creature at time t.
void appendCreature(std::vector<Vertex>& out, const Lighting& lighting, const CreatureSpawn& c, float t);

// The player's own body, for mirrors and portals. `place` takes standing space
// (forward +x, left +y, up +z, feet at the origin) to the world.
void appendPlayer(std::vector<Vertex>& out, const Lighting& lighting, int sector, const M4& place, float walked, float stride);
void appendMine(std::vector<Vertex>& out, V3 position, V3 up, bool armed, float t);
// The glowing edge of a free-standing portal, and the mask for one of its sides.
void appendRim(std::vector<Vertex>& out, const PortalFrame& frame, float half);
void appendPortalMask(std::vector<Vertex>& out, const PortalFrame& frame, float half);

constexpr int kTextureSize = 64;
enum Layer { kPanel, kFloor, kCeiling, kOrganic, kCrate, kTrim, kSkin, kLayerCount };
std::vector<uint8_t> buildTexture(int layer);  // RGBA8, kTextureSize squared

}  // namespace prey
