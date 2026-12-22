// CPU-side scene construction: rooms with light maps, portal masks, the
// creature mesh and the textures. No GPU dependency.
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

// How a surface is drawn.
struct Look {
  int layer{};
  V3 tint{1, 1, 1}, reflect;
  float u{.5f}, v{.5f};  // pictures per metre; 0: one picture fills the face
};

struct SceneGeometry {
  Lighting lighting;  // refers to the map, which must outlive it
  std::vector<Vertex> vertices;
  std::vector<Range> rooms;        // per sector: walls, ceiling, and the floor unless mirrored
  std::vector<Range> mirrorFloors; // per mirror; doubles as its stencil mask
  std::vector<Range> walls;        // per destructible wall
  std::vector<Range> props;        // per prop
  std::vector<Range> doors;        // per door: closed, in the room's own coordinates
  std::vector<Look> looks;         // per material of the map, then per wall: what its pieces are made of
  std::vector<Range> portalMasks;  // per portal
  Range fullscreen;                // clip-space triangle at far depth
  std::vector<std::vector<uint8_t>> textures;  // RGBA8, kTextureSize squared, by layer
};

SceneGeometry buildScene(const Map& map, LightOptions options = {});

// A box somewhere in the world, lit by hand: doors and flying pieces. `place` maps box space to the world.
void appendBox(std::vector<Vertex>& out, const Box& box, const M4& place, const Look& look, const std::vector<Lighting::Glow>& glows, V3 soft);
void appendDecal(std::vector<Vertex>& out, const Decal& d, V3 light);
// Fire, seen from `eye`: bright parts of a picture, to be added to what is behind.
void appendBlast(std::vector<Vertex>& out, const Blast& b, V3 up, V3 eye, float age);
// A fire that burns on, `t` seconds in.
void appendFlames(std::vector<Vertex>& out, V3 foot, V3 up, float size, V3 eye, float t);
// Letters over the finished picture. Positions are those of the screen, -1 to 1; `high` is a letter's height.
void appendText(std::vector<Vertex>& out, const std::string& text, float left, float top, float high, float aspect, V3 color);
float textWidth(const std::string& text, float high, float aspect);
void appendGlow(std::vector<Vertex>& out, V3 center, float radius, V3 color, V3 eye, float turn = 0);

// Appends the animated, Gouraud-lit creature at time t.
void appendCreature(std::vector<Vertex>& out, const Lighting& lighting, const CreatureSpawn& c, float t);

// A small glowing diamond: bolts, sparks, muzzle glow.
// The light that takes people up. t: seconds since it appeared, out of `whole`.
void appendBeam(std::vector<Vertex>& out, V3 foot, V3 up, float t, float whole, V3 eye);
void appendSpark(std::vector<Vertex>& out, V3 center, float radius, V3 color);
// The player's revolver, held in front of the camera.
struct HeldGun {
  bool softFlash{};  // the fire at the muzzle is drawn separately
  int sector{};
  V3 eye, forward, right, up{0, 0, 1};  // up: against gravity
  float sinceShot{100};  // seconds
  float reload{-1};      // 0..1 while reloading
  float bob{}, stride{}; // walking
  int turned{};          // chambers the cylinder has moved on
  float raised{1};       // 0..1 while it is drawn
  bool blaster{}, melee{};  // else the revolver
  float aim{};           // 0..1: raised to the eye
  float side{};          // blaster: which barrel fired, -1 or 1
};
// Gun space (forward +x, left +y, up +z) to the world, with the kick, sway and so on in it.
M4 gunPlace(const HeldGun& g);
// Light on the gun: what is around, a little of its own, and the flash of a shot.
struct GunLight { std::vector<Lighting::Glow> glows; V3 soft; };
GunLight gunLight(const Lighting& lighting, const HeldGun& g);
// The gun only; the hand is a model.
void appendRevolver(std::vector<Vertex>& out, const HeldGun& g, const M4& place, const GunLight& light);
void appendMine(std::vector<Vertex>& out, V3 position, V3 up, bool armed, float t);
// The glowing edge of a free-standing portal, and the mask for one of its sides.
void appendRim(std::vector<Vertex>& out, const PortalFrame& frame, float half);
void appendRings(std::vector<Vertex>& out, const Lighting& lighting, int sector, const PortalFrame& frame, float half, float t);
void appendPortalMask(std::vector<Vertex>& out, const PortalFrame& frame, float half, bool round = false);

constexpr int kTextureSize = 256;
enum Layer { kPanel, kFloor, kCeiling, kOrganic, kCrate, kTrim, kSkin, kGlow, kArmor, kCloth, kLeather, kMetal, kFlesh,
             kPlaster, kPlanks, kTiles, kDirt, kRug, kRock, kStone, kWood, kChecker, kCorrugated, kHazard, kFire, kShock, kFont,
             kHair, kFaceTalon, kFaceMan, kFaceMary, kFaceOld, kChina, kLayerCount };
std::vector<uint8_t> buildTexture(int layer);  // RGBA8, kTextureSize squared
// How much a surface of this kind shines, kept in the alpha of its picture.
float glossOf(int layer);
void setGloss(std::vector<uint8_t>& rgba, float gloss);
// The shadow that some vertices throw on a floor, as light from `from` would make it.
void appendShadow(std::vector<Vertex>& out, Range of, V3 foot, V3 up, V3 from);
// The glow around a lamp: it always faces the eye and never sinks into the wall behind.
void appendCorona(std::vector<Vertex>& out, V3 at, float radius, V3 color, V3 eye);
// A 64x64 picture made four times as large: smooth, crisp again, with relief and grain.
std::vector<uint8_t> enlarge(const std::vector<uint8_t>& rgba, float relief, int seed);

}  // namespace prey
