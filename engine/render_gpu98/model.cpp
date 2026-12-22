#include "model.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace prey {
namespace {

const std::array<const char*, kBoneCount> kBoneNames = {
    "root", "pelvis", "chest", "head", "arm_r", "arm_l", "forearm_r", "forearm_l", "hand_r", "hand_l",
    "thigh_r", "thigh_l", "shin_r", "shin_l", "foot_r", "foot_l", "weapon"};

struct Stuff { const char* name; Layer layer; float shine; };
const Stuff kMaterials[] = {{"armor", kArmor, .5f}, {"cloth", kCloth, 0}, {"leather", kLeather, .12f}, {"metal", kMetal, .9f},
                               {"skin", kFlesh, .06f}, {"wood", kWood, .2f}, {"glow", kGlow, 0}, {"grown", kOrganic, .1f}, {"china", kPlaster, .5f},
                               {"hair", kHair, .35f}, {"face_talon", kFaceTalon, .06f}, {"face_man", kFaceMan, .06f}, {"face_mary", kFaceMary, .07f}, {"face_old", kFaceOld, .05f}};

M4 frameOf(V3 origin, V3 z, V3 hint) {
  z = normalize(z);
  V3 y = normalize(cross(z, hint));
  if (length(y) < .5f) y = normalize(cross(z, {0, 0, 1}));
  V3 x = cross(y, z), axes[3] = {x, y, z};
  M4 m;
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) m.at(i, k) = axes[k][i];
    m.at(i, 3) = origin[i];
  }
  return m;
}

// The middle joint of a limb with bones a and b that reaches from `root` to `tip`, bent towards `pole`.
V3 joint(V3 root, V3& tip, float a, float b, V3 pole) {
  V3 to = tip - root;
  float d = std::clamp(length(to), std::abs(a - b) + .01f, (a + b) * .999f);
  V3 dir = normalize(to);
  tip = root + dir * d;
  float along = (a * a - b * b + d * d) / (2 * d), out = std::sqrt(std::max(a * a - along * along, 0.0f));
  return root + dir * along + normalize(pole - dir * dot(pole, dir)) * out;
}

}  // namespace

V3 Model::at(const std::string& name) const {
  for (const auto& p : points)
    if (p.first == name) return p.second;
  throw std::runtime_error("model has no point " + name);
}

V3 Model::lightFrom() const {
  float top = 0;
  for (const auto& p : points)
    if (p.first == "light") return p.second;
  for (const Part& p : parts)
    for (const Ring& r : p.rings) top = std::max(top, r.center.z + (p.alongX ? r.deep : 0));
  return {0, 0, top + .12f};
}

// Two more rings between every two, on a smooth curve, and more sides.
static Model::Part rounded(const Model::Part& p) {
  float size = 0;
  for (const Model::Ring& r : p.rings) size = std::max({size, r.wide, r.deep});
  if (p.hard || p.rings.size() < 3 || size < .018f) return p;  // on small things nobody would see it
  Model::Part out = p;
  out.rings.clear();
  out.sides = std::max(p.sides, std::min(p.sides * 3 / 2, 16));
  const int n = int(p.rings.size());
  for (int i = 0; i + 1 < n; ++i) {
    const Model::Ring &a = p.rings[size_t(std::max(i - 1, 0))], &b = p.rings[size_t(i)], &c = p.rings[size_t(i + 1)], &d = p.rings[size_t(std::min(i + 2, n - 1))];
    out.rings.push_back(b);
    for (float t : {1 / 3.0f, 2 / 3.0f}) {
      auto curve = [&](float w, float x, float y, float z) {
        float v = .5f * (2 * x + (y - w) * t + (2 * w - 5 * x + 4 * y - z) * t * t + (3 * x - w - 3 * y + z) * t * t * t);
        float low = std::min(x, y), high = std::max(x, y), room = (high - low) * .12f + .0005f;
        return std::clamp(v, low - room, high + room);  // rounder, but not fatter
      };
      Model::Ring r;
      for (int k = 0; k < 3; ++k) r.center[k] = curve(a.center[k], b.center[k], c.center[k], d.center[k]);
      int axis = p.alongX ? 0 : 2;
      r.center[axis] = b.center[axis] + (c.center[axis] - b.center[axis]) * t;
      r.wide = std::max(curve(a.wide, b.wide, c.wide, d.wide), 0.0f);
      r.deep = std::max(curve(a.deep, b.deep, c.deep, d.deep), 0.0f);
      r.square = b.square + (c.square - b.square) * t;
      out.rings.push_back(r);
    }
  }
  out.rings.push_back(p.rings.back());
  return out;
}

Model parseModel(std::istream& in, const std::string& source, const FindLook& materials) {
  Model model;
  std::string line;
  bool both = false, open = false;
  std::vector<Model::Part> done;
  Model::Part part;
  auto finish = [&](const std::string& where) {
    if (!open) return;
    open = false;
    if (part.rings.size() < 2) throw std::runtime_error(where + ": a part needs two rings or more");
    int axis = part.alongX ? 0 : 2;
    if (part.rings.back().center[axis] < part.rings.front().center[axis]) std::reverse(part.rings.begin(), part.rings.end());
    model.parts.push_back(part);
    if (!both) return;
    Model::Part twin = part;
    if (std::string(kBoneNames[size_t(part.bone)]).ends_with("_r")) ++twin.bone;  // the left one follows the right one
    for (auto& r : twin.rings) r.center.y = -r.center.y;
    model.parts.push_back(twin);
  };
  int number = 0;
  while (std::getline(in, line)) {
    std::string where = source + ":" + std::to_string(++number);
    line.resize(std::min(line.size(), line.find('#')));
    std::istringstream words(line);
    std::string kind;
    if (!(words >> kind)) continue;
    auto number_ = [&](const char* what) {
      float v;
      if (!(words >> v) || !std::isfinite(v)) throw std::runtime_error(where + ": expected " + what);
      return v;
    };
    if (kind == "tiles") {
      model.tiles = number_("texture tiles per metre");
    } else if (kind == "point") {
      std::string name;
      if (!(words >> name)) throw std::runtime_error(where + ": expected a name");
      V3 p;
      for (int i = 0; i < 3; ++i) p[i] = number_("position");
      model.points.push_back({name, p});
    } else if (kind == "part" || kind == "both") {
      finish(where);
      part = {};
      open = true;
      both = kind == "both";
      std::string bone, material, option;
      words >> bone >> material;
      auto b = std::find(kBoneNames.begin(), kBoneNames.end(), bone);
      if (b == kBoneNames.end()) throw std::runtime_error(where + ": unknown bone " + bone);
      part.bone = int(b - kBoneNames.begin());
      bool known = false;
      for (const Stuff& m : kMaterials)
        if (material == m.name) { part.layer = m.layer; part.shine = m.shine; part.glows = m.layer == kGlow; known = true; }
      const Look* look = known || !materials ? nullptr : materials(material);
      if (!known && !look) throw std::runtime_error(where + ": unknown material " + material);
      for (int i = 0; i < 3; ++i) part.tint[i] = number_("color");
      if (look) {
        part.layer = look->layer;
        part.tint = mul(part.tint, look->tint);
        part.acrossU = part.alongV = 1;
      }
      while (words >> option) {
        if (option == "hard") part.hard = true;
        else if (option == "x") part.alongX = true;
        else if (option == "turn") part.turn = number_("degrees") * 0.01745329252f;
        else if (option == "lit") part.glows = true;
        else if (option == "wrap") { part.acrossU = number_("pictures around"); part.alongV = number_("pictures along"); }
        else if (option == "sides") part.sides = int(number_("number of sides"));
        else throw std::runtime_error(where + ": unknown option " + option);
      }
      if (part.sides < 3 || part.sides > 32) throw std::runtime_error(where + ": sides must be from 3 to 32");
    } else if (kind == "ring") {
      if (!open) throw std::runtime_error(where + ": ring before the first part");
      Model::Ring r;
      for (int i = 0; i < 3; ++i) r.center[i] = number_("position");
      r.wide = number_("half width");
      r.deep = number_("half depth");
      if (words >> r.square) {}
      if (r.wide < 0 || r.deep < 0 || r.square < 1) throw std::runtime_error(where + ": sizes must not be negative, squareness at least 1");
      part.rings.push_back(r);
    } else {
      throw std::runtime_error(where + ": unknown line " + kind);
    }
  }
  finish(source + ":" + std::to_string(number));
  if (model.parts.empty()) throw std::runtime_error(source + ": no parts");
  for (const Model::Part& p : model.parts) model.fine.push_back(rounded(p));
  return model;
}

Model loadModel(const std::string& path, const FindLook& materials) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open model " + path);
  return parseModel(in, path, materials);
}

void appendModel(std::vector<Vertex>& out, const Model& model, const Bones& bones, const Shine& light) {
  std::vector<V3> at, normal, shade;
  std::vector<float> turnsC, turnsS;
  for (const Model::Part& part : light.fine ? model.fine : model.parts) {
    const M4& bone = bones[size_t(part.bone)];
    const int n = part.sides, rows = int(part.rings.size());
    at.assign(size_t(rows * n), {});
    turnsC.resize(size_t(n));
    turnsS.resize(size_t(n));
    for (int s = 0; s < n; ++s) {
      // Half a step on, so that boxes with 4 or 8 sides have their corners where one expects them.
      float a = (float(s) + .5f) / float(n) * 6.283185307f;
      turnsC[size_t(s)] = std::cos(a);
      turnsS[size_t(s)] = std::sin(a);
    }
    for (int r = 0; r < rows; ++r) {
      const Model::Ring& ring = part.rings[size_t(r)];
      for (int s = 0; s < n; ++s) {
        float c = turnsC[size_t(s)], i = turnsS[size_t(s)], u = c, v = i;
        if (ring.square != 2) {
          float power = 2 / ring.square;
          u = std::copysign(std::pow(std::abs(c), power), c);
          v = std::copysign(std::pow(std::abs(i), power), i);
        }
        V3 p = part.alongX ? V3{0, u * ring.wide, v * ring.deep} : V3{u * ring.deep, v * ring.wide, 0};
        p = ring.center + p;
        if (part.turn != 0) p = {p.x * std::cos(part.turn) - p.y * std::sin(part.turn), p.x * std::sin(part.turn) + p.y * std::cos(part.turn), p.z};
        at[size_t(r * n + s)] = point(bone, p);
      }
    }
    auto pos = [&](int r, int s) { return at[size_t(r * n + (s % n + n) % n)]; };
    normal.assign(at.size(), {});
    for (int r = 0; r + 1 < rows; ++r)
      for (int s = 0; s < n; ++s) {
        V3 face = cross(pos(r + 1, s + 1) - pos(r, s), pos(r + 1, s) - pos(r, s + 1));  // weighted by area
        for (int k : {r * n + s, r * n + (s + 1) % n, (r + 1) * n + s, (r + 1) * n + (s + 1) % n}) normal[size_t(k)] = normal[size_t(k)] + face;
      }
    auto lightOn = [&](V3 p, V3 nrm) {
      if (part.glows) return part.tint;
      V3 lit = mul(light.soft * (.8f + .2f * nrm.z) + Lighting::shine(light.glows, p, nrm), part.tint);
      if (part.shine > 0) {
        V3 away = normalize(p - light.eye), mirrored = away - nrm * (2 * dot(away, nrm));
        for (const auto& l : light.glows) {
          V3 to = l.position - p;
          float d = length(to), f = std::max(dot(mirrored, to) / std::max(d, 1e-4f), 0.0f);
          if (d < l.radius) lit = lit + l.color * (part.shine * .45f * f * f * f * f * f * f * f * f * (1 - d / l.radius));
        }
        float rim = 1 - std::abs(dot(away, nrm));
        lit = lit + light.soft * (part.shine * .5f * rim * rim * rim);
      }
      return lit;
    };
    auto vertex = [&](V3 p, V3 nrm, float u, float v) { return Vertex{p, {u, part.glows && part.layer == kGlow ? .5f : v, float(part.layer)}, lightOn(p, nrm), Lighting::kFullyLit}; };
    if (!part.hard) {  // neighbours share their corners, and so the light on them
      shade.resize(at.size());
      for (size_t k = 0; k < at.size(); ++k) shade[k] = lightOn(at[k], normalize(normal[k]));
    }
    // Room for all of it at once; what is not used goes again.
    const size_t start = out.size();
    out.resize(start + size_t((rows - 1) * n * 6 + n * 6));
    Vertex* to = out.data() + start;
    float along = 0, whole = 0;
    for (int r = 0; r + 1 < rows; ++r) whole += length(part.rings[size_t(r + 1)].center - part.rings[size_t(r)].center);
    for (int r = 0; r + 1 < rows; ++r) {
      const Model::Ring &a = part.rings[size_t(r)], &b = part.rings[size_t(r + 1)];
      float next = along + std::max(length(b.center - a.center), std::abs(a.wide - b.wide)) * model.tiles;
      if (part.alongV > 0) next = along + length(b.center - a.center) / std::max(whole, 1e-4f) * part.alongV;
      float round = part.acrossU > 0 ? part.acrossU : 4 * std::max(a.wide + a.deep, b.wide + b.deep) * model.tiles / 1.2f;
      for (int s = 0; s < n; ++s) {
        V3 p[4] = {pos(r, s), pos(r, s + 1), pos(r + 1, s + 1), pos(r + 1, s)};
        V3 flat = normalize(cross(p[2] - p[0], p[3] - p[1]));
        if (length(flat) < .5f) continue;
        Vertex q[4];
        for (int k = 0; k < 4; ++k) {
          int row = r + (k > 1), side = s + (k == 1 || k == 2);
          const float across = (float(side) + (part.layer >= kFaceTalon ? .5f : 0)) / float(n) * round, up = part.alongV > 0 ? 1 - (k > 1 ? next : along) : k > 1 ? next : along;
          q[k] = Vertex{p[k], {across, part.glows && part.layer == kGlow ? .5f : up, float(part.layer)}, part.hard ? lightOn(p[k], flat) : shade[size_t(row * n + side % n)], Lighting::kFullyLit};
        }
        for (int k : {0, 1, 2, 0, 2, 3}) *to++ = q[k];
      }
      along = next;
    }
    for (int end : {0, rows - 1}) {  // lids
      const Model::Ring& ring = part.rings[size_t(end)];
      if (ring.wide < 1e-4f || ring.deep < 1e-4f) continue;
      V3 centre = ring.center;
      if (part.turn != 0) centre = {centre.x * std::cos(part.turn) - centre.y * std::sin(part.turn), centre.x * std::sin(part.turn) + centre.y * std::cos(part.turn), centre.z};
      V3 middle = point(bone, centre), nrm = normalize(cross(pos(end, 1) - middle, pos(end, 0) - middle)) * (end ? -1.0f : 1.0f);
      for (int s = 0; s < n; ++s) {
        auto rim = [&](int k) {
          float a = (float(k) + .5f) / float(n) * 6.283185307f;
          return vertex(pos(end, k), nrm, std::cos(a) * ring.deep * model.tiles, std::sin(a) * ring.wide * model.tiles);
        };
        Vertex m = vertex(middle, nrm, 0, 0), a = rim(s), b = rim(s + 1);
        *to++ = m;
        *to++ = end ? a : b;
        *to++ = end ? b : a;
      }
    }
    out.resize(size_t(to - out.data()));
  }
}

Bones poseBones(const Pose& p, const M4& place) {
  Bones b;
  auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  const float phase = p.walked * 4.2f, fall = smooth(p.fallen);
  M4 stand = place;
  if (fall > 0) {  // the knees give way, then the body topples backwards
    float a = fall * fall * 1.52f;
    M4 tilt;
    tilt.at(0, 0) = tilt.at(2, 2) = std::cos(a);
    tilt.at(0, 2) = -std::sin(a);
    tilt.at(2, 0) = std::sin(a);
    tilt.at(2, 3) = .13f * fall;
    stand = stand * tilt;
  }
  float breathe = std::sin(p.breath * 1.9f) * .004f;
  float bob = std::abs(std::cos(phase)) * .025f * p.stride - .02f * p.stride - .02f * p.ready;
  float sway = std::sin(phase) * p.stride;
  float buckle = std::sin(std::min(p.fallen * 2, 1.0f) * 3.14159265f) * .22f;
  V3 hips{-.02f * p.ready, .015f * sway, .93f + bob - buckle};
  float lean = .06f + .1f * p.stride + .1f * p.ready - .4f * p.hurt - .25f * fall, twist = .12f * sway - .4f * p.ready * float(p.armed);
  V3 spine = normalize({std::sin(lean), .02f * sway, std::cos(lean)});
  V3 front = normalize({std::cos(twist), std::sin(twist), 0});
  b[kPelvis] = frameOf(hips, normalize(V3{lean * .4f, 0, 1}), {1, .1f * sway, 0});
  b[kChest] = frameOf(hips + spine * .14f, spine, front);
  V3 neck = point(b[kChest], {0, 0, .42f + breathe});
  b[kHeadBone] = frameOf(neck, normalize(V3{.05f - .5f * p.hurt - .3f * fall, 0, 1}), {1, 0, -.1f});

  for (int side = 0; side < 2; ++side) {
    float y = side ? 1.0f : -1.0f;  // 0: right
    float swing = std::sin(phase) * y, lift = std::max(0.0f, std::cos(phase) * y) * .13f * p.stride;
    V3 hip = point(b[kPelvis], {0, y * .095f, -.03f});
    V3 ankle{swing * .27f * p.stride + (side ? .13f : -.13f) * p.ready * (1 - p.stride) + .1f * fall, y * (.11f + .05f * p.ready + .08f * fall), .09f + lift};
    V3 knee = joint(hip, ankle, .43f, .43f, {1, y * .15f, 0});
    b[size_t(kThighR + side)] = frameOf(hip, knee - hip, {1, 0, 0});
    b[size_t(kShinR + side)] = frameOf(knee, ankle - knee, {1, 0, 0});
    float toe = lift > 0 ? -.35f * lift / .13f : 0;
    b[size_t(kFootR + side)] = frameOf(ankle, {std::sin(-toe), 0, std::cos(toe)}, {1, y * .15f, toe});
  }

  // The weapon is placed first, then the hands reach for it.
  float up = p.ready;
  V3 grip = point(b[kChest], V3{.21f, -.10f, .08f} * (1 - up) + V3{.22f, -.10f, .30f} * up);
  V3 aim = normalize(normalize(V3{.62f, .52f, -.5f}) * (1 - up) + V3{std::cos(p.aimPitch), 0, std::sin(p.aimPitch)} * up);
  grip = grip + aim * (-.05f * p.hurt);
  M4& weapon = b[kWeapon];
  V3 left = normalize(cross({0, 0, 1}, aim)), high = cross(aim, left), axes[3] = {aim, left, high};
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) weapon.at(i, k) = axes[k][i];
    weapon.at(i, 3) = grip[i];
  }
  for (int side = 0; side < 2; ++side) {
    float y = side ? 1.0f : -1.0f;
    V3 shoulder = point(b[kChest], {0, y * .215f, .335f});
    V3 hand;
    if (p.armed && fall < .5f) hand = side ? point(weapon, {.27f, .015f, -.02f}) : point(weapon, {-.015f, -.005f, -.06f});
    else hand = V3{.05f - std::sin(phase) * y * .2f * p.stride + .1f * fall, y * (.29f + .25f * fall), .83f + .25f * fall};
    V3 elbow = joint(shoulder, hand, .29f, .27f, {-.5f, y * .6f, -.8f});
    b[size_t(kArmR + side)] = frameOf(shoulder, elbow - shoulder, {1, 0, 0});
    b[size_t(kForearmR + side)] = frameOf(elbow, hand - elbow, {1, 0, .2f});
    b[size_t(kHandR + side)] = frameOf(hand, hand - elbow, p.armed && fall < .5f ? high : V3{1, 0, 0});
  }
  for (M4& m : b) m = stand * m;
  return b;
}

Bones poseBeast(const Pose& p, const M4& place) {
  Bones b;
  auto smooth = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); };
  const float phase = p.walked * 3.6f, fall = smooth(p.fallen), breathe = std::sin(p.breath * 2.6f) * .008f;
  M4 stand = place;
  if (fall > 0) {  // over onto its side
    float a = fall * fall * 1.45f;
    M4 tilt;
    tilt.at(1, 1) = tilt.at(2, 2) = std::cos(a);
    tilt.at(1, 2) = -std::sin(a);
    tilt.at(2, 1) = std::sin(a);
    tilt.at(2, 3) = .2f * fall;
    stand = stand * tilt;
  }
  float bound = std::sin(phase * 2) * p.stride, crouch = .14f * smooth(p.ready), sink = .18f * fall;
  V3 hips{-.42f - .05f * crouch, 0, .80f + .035f * bound - crouch * .5f - sink}, chest{.18f, 0, .84f - .04f * bound - crouch - sink + breathe};
  V3 spine = normalize(chest - hips);
  auto level = [&](V3 at, V3 ahead, float yaw) {  // x ahead, z up
    ahead = normalize(V3{ahead.x * std::cos(yaw) - ahead.y * std::sin(yaw), ahead.x * std::sin(yaw) + ahead.y * std::cos(yaw), ahead.z});
    V3 y = normalize(cross({0, 0, 1}, ahead)), z = cross(ahead, y), axes[3] = {ahead, y, z};
    M4 m;
    for (int i = 0; i < 3; ++i) {
      for (int k = 0; k < 3; ++k) m.at(i, k) = axes[k][i];
      m.at(i, 3) = at[i];
    }
    return m;
  };
  float swing = std::sin(phase) * .06f * p.stride;
  b[kPelvis] = level(hips, spine, -swing);
  b[kChest] = level(chest, spine, swing);
  // The head stays low, lifts when it roars and darts forward when it bites.
  float dart = p.hurt, lift = p.aimPitch;
  b[kHeadBone] = level(point(b[kChest], {.30f + .16f * dart, 0, .05f - .05f * crouch}), normalize(V3{1, 0, -.22f + .5f * lift + .2f * dart}), std::sin(p.breath * .7f) * .12f * (1 - p.stride));
  for (int side = 0; side < 2; ++side) {
    float y = side ? 1.0f : -1.0f;
    float front = phase + (side ? 0 : 3.14159f), back = front + 2.2f;
    V3 shoulder = point(b[kChest], {.06f, y * .19f, -.04f}), hip = point(b[kPelvis], {0, y * .17f, -.03f});
    V3 paw{.26f + std::sin(front) * .30f * p.stride + .1f * crouch, y * (.23f + .2f * fall), .06f + std::max(0.0f, std::cos(front)) * .15f * p.stride};
    V3 heel{-.46f + std::sin(back) * .32f * p.stride, y * (.22f + .2f * fall), .10f + std::max(0.0f, std::cos(back)) * .16f * p.stride};
    V3 elbow = joint(shoulder, paw, .40f, .42f, {-1, y * .25f, 0}), knee = joint(hip, heel, .40f, .42f, {1, y * .2f, 0});
    b[size_t(kArmR + side)] = frameOf(shoulder, elbow - shoulder, {1, 0, 0});
    b[size_t(kForearmR + side)] = frameOf(elbow, paw - elbow, {1, 0, 0});
    b[size_t(kHandR + side)] = level(paw, {1, y * .1f, 0}, 0);
    b[size_t(kThighR + side)] = frameOf(hip, knee - hip, {1, 0, 0});
    b[size_t(kShinR + side)] = frameOf(knee, heel - knee, {1, 0, 0});
    b[size_t(kFootR + side)] = level(heel, {1, y * .1f, 0}, 0);
  }
  for (M4& m : b) m = stand * m;
  return b;
}

}  // namespace prey
