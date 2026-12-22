// Low-polygon models from text files (docs/MODELS.md): lofts of rounded or boxy cross-sections
// that hang on bones. No GPU dependency.
#pragma once
#include <array>
#include <functional>
#include <istream>
#include <string>
#include <vector>

#include "scene.hpp"

namespace prey {

enum BoneId {
  kRoot, kPelvis, kChest, kHeadBone, kArmR, kArmL, kForearmR, kForearmL, kHandR, kHandL,
  kThighR, kThighL, kShinR, kShinL, kFootR, kFootL, kWeapon, kBoneCount
};
using Bones = std::array<M4, kBoneCount>;

struct Model {
  struct Ring { V3 center; float wide{}, deep{}, square{2}; };  // half sizes; square 2: ellipse, more: box
  struct Part {
    int bone{}, layer{}, sides{8};
    V3 tint;
    bool hard{};     // flat faces instead of smooth ones
    bool glows{};    // needs no light
    bool alongX{};   // rings follow each other along x rather than z
    float shine{};
    float turn{};    // about z, radians
    float acrossU{}, alongV{};  // 0: by size; else so many pictures around and along
    std::vector<Ring> rings;
  };
  float tiles{2};  // of texture per metre
  std::vector<Part> parts, fine;  // fine: the same with rounder shapes, for when somebody is close
  std::vector<std::pair<std::string, V3>> points;  // named places, such as the muzzle
  V3 at(const std::string& name) const;
  V3 lightFrom() const;  // the point "light", or a little above the top
};

// Both throw std::runtime_error with "<source>:<line>: message".
// `materials` finds those of a map, for models that belong to one.
using FindLook = std::function<const Look*(const std::string&)>;
Model parseModel(std::istream& in, const std::string& source, const FindLook& materials = {});
Model loadModel(const std::string& path, const FindLook& materials = {});

struct Shine { std::vector<Lighting::Glow> glows; V3 soft, eye; bool fine{}; };
void appendModel(std::vector<Vertex>& out, const Model& model, const Bones& bones, const Shine& light);

// Where the bones of a person are. Standing space: forward +x, left +y, up +z, feet at the origin.
struct Pose {
  float walked{}, stride{};  // metres on foot, and 0..1 how fast
  float ready{};             // 0: weapon lowered, 1: aiming
  float aimPitch{};
  float hurt{};              // 0..1: thrown back by a hit
  float fallen{};            // 0..1
  float breath{};            // seconds
  bool armed{};
};
Bones poseBones(const Pose& p, const M4& place);
// Something on four legs; its front legs are the arm bones. `ready` is how far it crouches to bite.
Bones poseBeast(const Pose& p, const M4& place);

}  // namespace prey
