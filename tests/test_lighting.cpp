#include <sstream>

#include "../engine/render_gpu98/model.hpp"
#include "../engine/render_gpu98/picture.hpp"
#include "../engine/render_gpu98/scene.hpp"
#include "check.hpp"
using namespace prey;

static Map parse(const std::string& body) {
  std::istringstream in("version 1\n" + body);
  return parseMap(in, "test");
}
static float grey(V3 c) { return (c.x + c.y + c.z) / 3; }

// Baked light at a point of the scene, read back from the atlas like the GPU does.
static V3 lightAt(const SceneGeometry& g, V3 p) {
  const Lighting& l = g.lighting;
  const Vertex* best[3]{};
  for (const Range& r : g.rooms)
    for (uint32_t i = r.first; i < r.first + r.count; i += 3) {
      const Vertex* v = &g.vertices[i];
      if (v->light.x == Lighting::kFullyLit.x && v->light.y == Lighting::kFullyLit.y) continue;
      V3 n = cross(v[1].position - v[0].position, v[2].position - v[0].position);
      if (std::abs(dot(normalize(n), p - v[0].position)) > 1e-3f) continue;
      bool in = true;
      for (int k = 0; k < 3; ++k)
        in &= dot(cross(v[(k + 1) % 3].position - v[k].position, p - v[k].position), n) >= -1e-3f;
      if (in) for (int k = 0; k < 3; ++k) best[k] = v + k;
    }
  if (!best[0]) throw std::runtime_error("no surface there");
  V3 a = best[0]->position, e1 = best[1]->position - a, e2 = best[2]->position - a, d = p - a, n = cross(e1, e2);
  float s = dot(cross(d, e2), n) / dot(n, n), t = dot(cross(e1, d), n) / dot(n, n);
  auto mix = [&](float LightUv::*m) {
    return best[0]->light.*m * (1 - s - t) + best[1]->light.*m * s + best[2]->light.*m * t;
  };
  float x = mix(&LightUv::x) - 0.5f, y = mix(&LightUv::y) - 0.5f;
  int ix = int(x), iy = int(y);
  V3 sum;
  for (int j = 0; j < 2; ++j)
    for (int i = 0; i < 2; ++i) {
      float w = (i ? x - float(ix) : 1 - x + float(ix)) * (j ? y - float(iy) : 1 - y + float(iy));
      if (w <= 0) continue;
      const uint8_t* px = &l.pixels()[size_t((iy + j) * l.width() + ix + i) * 4];
      sum = sum + V3{float(px[0]), float(px[1]), float(px[2])} * (w / 255);
    }
  return sum;
}

int main() {
  // A wall splits the room; the lamp is on one side and there is a gap at the end.
  const std::string split =
      "sector a green 0 0 0 10 8 4\nspawn a 1 1 1.7\nlight a 2 2 3 1 1 1 9\n"
      "brush a 1 0 0 5.2 auto -1 0 0 -4.8 auto 0 1 0 6 auto 0 -1 0 0 auto 0 0 1 4 auto 0 0 -1 0 auto\n";
  Map room = parse(split);
  SceneGeometry dark = buildScene(room, {0, 0.25f}), lit = buildScene(room);
  V3 behind{7, 1, 0}, front{2, 2, 0};
  CHECK(grey(lightAt(dark, front)) > 0.3f);
  CHECK_NEAR(grey(lightAt(dark, behind)), grey(dark.lighting.ambient(0)), 0.005);  // only the bounce gets there
  V3 pastGap{7, 7, 0};  // sees the lit end wall, but not the lamp
  CHECK(grey(lightAt(lit, pastGap)) > 1.8f * grey(lightAt(dark, pastGap)));
  CHECK(grey(lightAt(lit, pastGap)) < 0.3f * grey(lightAt(lit, front)));
  // Every bounce adds less than the one before, so the light settles.
  float last = grey(dark.lighting.total(4, front)), step = 1;
  for (int bounces = 1; bounces <= 5; ++bounces) {
    float now = grey(buildScene(room, {bounces, 0.25f}).lighting.total(4, front));
    CHECK(now > last && now - last < step);
    step = now - last;
    last = now;
  }
  CHECK(step < 0.01f);

  // No dark seam at the foot of the wall, and no light leaking under it.
  V3 foot = lightAt(dark, {4.75f, 2, 0}), near = lightAt(dark, {4.4f, 2, 0});
  CHECK(grey(foot) > 0.75f * grey(near));
  CHECK_NEAR(grey(lightAt(dark, {5.25f, 2, 0})), grey(dark.lighting.ambient(0)), 0.02);

  // The same at a wall whose foot falls between two samples, one of them buried.
  auto wallAt = [](const char* near, const char* far) {
    return parse(std::string("sector a green 0 0 0 10 8 4\nspawn a 1 1 1.7\nlight a 2 2 3 1 1 1 9\nbrush a -1 0 0 -") + near +
                 " auto 1 0 0 " + far + " auto 0 1 0 8 auto 0 -1 0 0 auto 0 0 1 4 auto 0 0 -1 0 auto\n");
  };
  Map sealed = wallAt("4.9", "5.6");
  SceneGeometry shut = buildScene(sealed);
  CHECK(grey(lightAt(shut, {4.88f, 2, 0})) > 0.75f * grey(lightAt(shut, {4.5f, 2, 0})));
  // It reaches from side to side, so not even bounced light gets past.
  for (V3 p : {V3{6, 2, 0}, V3{9, 7, 0}, V3{10, 4, 2}, V3{7, 4, 4}})
    CHECK_NEAR(grey(lightAt(shut, p)), grey(shut.lighting.ambient(0)), 0.005);

  // Same bake twice gives the same picture, whatever the threads did.
  CHECK(buildScene(room).lighting.pixels() == lit.lighting.pixels());

  // A lamp shines through a portal, only through it, and in the right place.
  const std::string rooms = "sector a green 0 0 0 10 10 4\nsector b green 20 0 0 30 10 4\nspawn a 1 1 1.7\nlight a 8 5 1 1 0 0 9\n";
  const std::string link = "portal p a b 10 5 1 0 1 0 0 0 1 0 2\nportal q b a 20 5 1 0 -1 0 0 0 1 0 2\n";
  Map apart = parse(rooms), joined = parse(rooms + link);
  SceneGeometry closed = buildScene(apart, {0, 0.25f}), open = buildScene(joined, {0, 0.25f});
  CHECK_NEAR(lightAt(closed, {22, 5, 0}).x, closed.lighting.ambient(1).x, 0.005);
  CHECK(lightAt(open, {22, 5, 0}).x > lightAt(closed, {22, 5, 0}).x + 0.05f);
  CHECK_NEAR(lightAt(open, {22, 8.5f, 0}).x, open.lighting.ambient(1).x, 0.005);  // outside the beam
  // The unbroken distance through the portal decides the brightness.
  V3 up{0, 0, 1};
  CHECK_NEAR(open.lighting.direct(1, {22, 5, 0}, up).x, open.lighting.direct(0, {4, 5, 0}, up).x, 1e-4);
  // Bounces travel through as well: the ceiling past the doorway sees no lamp.
  SceneGeometry bounced = buildScene(joined);
  V3 ceiling{22.5f, 5, 4};
  CHECK_NEAR(lightAt(open, ceiling).x, open.lighting.ambient(1).x, 0.005);
  CHECK(lightAt(bounced, ceiling).x > lightAt(open, ceiling).x + 0.015f);

  // Shipped maps: every luxel ends up lit by something, at least the ambient.
  for (const char* name : {"e3_97", "ch01_earth_opening", "portal_lab", "gravity_lab", "service_deck"}) {
    Map m = loadMap(std::string(PREY_MAP_DIR) + "/" + name + ".p98map");
    SceneGeometry g = buildScene(m);
    const auto& px = g.lighting.pixels();
    int black = 0;
    for (size_t i = 0; i < px.size(); i += 4) black += px[i + 3] && !px[i] && !px[i + 1] && !px[i + 2];
    CHECK(black == 0);
    CHECK(g.lighting.height() <= 2048);
  }
  // Red light from the nest reaches the deck around the balcony doorway.
  Map deck = loadMap(std::string(PREY_MAP_DIR) + "/service_deck.p98map");
  SceneGeometry g = buildScene(deck);
  V3 at = lightAt(g, {12, 13.7f, 2.5f}), away = lightAt(g, {18, 13.7f, 2.5f});
  CHECK(at.x / at.z > 1.1f * away.x / away.z);
  {  // A strip lights the wall across from it in its own colour, and more than the wall it hangs on.
    Map m = parse("sector a slate 0 0 0 6 6 4\nspawn a 3 3 1.7\nstrip a 0.01 2.3 2 0.01 3.7 2 1 0 0 0.2 2 0.2 0.2 9\n");
    CHECK(m.lights.size() == 2 && m.strips.size() == 1);
    SceneGeometry g = buildScene(m);
    V3 across = lightAt(g, {6, 3, 2});
    CHECK(across.x > across.y * 2.5f && across.x > 0.1f);
    CHECK(g.textures.size() == size_t(kLayerCount) && g.textures[0].size() == size_t(kTextureSize) * kTextureSize * 4);
  }
  for (const char* bad : {"strip a 0.01 2 2 0.01 2 2 1 0 0 0.2 1 1 1 9\n", "strip a 0.01 2 2 0.01 3 2 0 1 0 0.2 1 1 1 9\n",
                          "polished a 0 0 0 1 1 0.5\n", "relight a 1 1 1\n", "rip_rings nothing\n"}) {
    bool threw = false;
    try { parse(std::string("sector a slate 0 0 0 6 6 4\nspawn a 3 3 1.7\n") + bad); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
  }
  {  // Pictures: a 2x2 image as BMP with 24 and 8 bits, and as TGA, plain and packed.
    auto word = [](std::vector<uint8_t>& f, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) f.push_back(uint8_t(v >> (8 * i))); };
    auto bmp = [&](int bits, std::vector<uint8_t> rest, uint32_t pixels) {
      std::vector<uint8_t> f{'B', 'M'};
      word(f, 0, 4); word(f, 0, 4); word(f, pixels, 4); word(f, 40, 4); word(f, 2, 4); word(f, 2, 4); word(f, 1, 2); word(f, uint32_t(bits), 2);
      for (int i = 0; i < 6; ++i) word(f, 0, 4);
      f.insert(f.end(), rest.begin(), rest.end());
      return f;
    };
    auto tga = [&](uint8_t kind, std::vector<uint8_t> rest) {
      std::vector<uint8_t> f{0, 0, kind, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, 0, 24, 0};
      f.insert(f.end(), rest.begin(), rest.end());
      return f;
    };
    // Bottom row green, green; top row red, blue. Files hold blue first, and the bottom row first.
    const std::vector<uint8_t> want{255, 0, 0, 255, 0, 0, 255, 255, 0, 255, 0, 255, 0, 255, 0, 255};
    std::vector<uint8_t> packed = tga(10, {0x81, 0, 255, 0, 0x01, 0, 0, 255, 255, 0, 0});
    CHECK(decodePicture(bmp(24, {0, 255, 0, 0, 255, 0, 9, 9, 0, 0, 255, 255, 0, 0, 9, 9}, 54), "a").rgba == want);
    CHECK(decodePicture(bmp(8, {0, 255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0, 0, 0, 9, 9, 1, 2, 9, 9}, 66), "b").rgba == want);
    CHECK(decodePicture(tga(2, {0, 255, 0, 0, 255, 0, 0, 0, 255, 255, 0, 0}), "c").rgba == want);
    CHECK(decodePicture(packed, "d").rgba == want);
    for (size_t n = 0; n < packed.size(); ++n) {  // cut short anywhere: an error, never a crash
      bool threw = false;
      try { decodePicture({packed.begin(), packed.begin() + long(n)}, "e"); } catch (const std::runtime_error&) { threw = true; }
      CHECK(threw);
    }
    CHECK(resizeTile(decodePicture(packed, "f"), 2) == want);
  }
  {  // Models: every shipped one loads, faces outwards, and people have sensible proportions.
    for (const char* name : {"guard", "player", "hand", "blaster"}) {
      Model model = loadModel(std::string(PREY_MODEL_DIR) + "/" + name + ".p98model");
      Bones bones;
      bool person = name[0] == 'g' || name[0] == 'p';
      if (person) bones = poseBones({}, M4{});
      Shine dark{{}, {1, 1, 1}, {5, 0, 1}};
      float low = 1e9f, high = -1e9f;
      for (size_t p = 0; p < model.parts.size(); ++p) {
        Model one = model;
        one.parts = {model.parts[p]};
        std::vector<Vertex> v;
        appendModel(v, one, bones, dark);
        CHECK(!v.empty() && v.size() % 3 == 0);
        float volume = 0;  // positive if all triangles are wound to face outwards
        for (size_t i = 0; i < v.size(); i += 3) {
          V3 o = v[0].position;
          volume += dot(v[i].position - o, cross(v[i + 1].position - o, v[i + 2].position - o)) / 6;
        }
        CHECK(volume > 0);
        for (const Vertex& q : v) { low = std::min(low, q.position.z); high = std::max(high, q.position.z); }
      }
      if (person) CHECK(std::abs(low) < 0.04f && high > 1.68f && high < 1.92f);
    }
    // Hands stay on the weapon and feet near the ground, whatever the pose.
    for (float walked = 0; walked < 3; walked += 0.1f)
      for (float ready : {0.0f, 0.5f, 1.0f}) {
        Pose p;
        p.armed = true;
        p.walked = walked;
        p.stride = 1;
        p.ready = ready;
        Bones b = poseBones(p, M4{});
        CHECK(length(point(b[kHandR], {}) - point(b[kWeapon], {-.015f, -.005f, -.06f})) < 0.03f);
        CHECK(length(point(b[kHandL], {}) - point(b[kWeapon], {.27f, .015f, -.02f})) < 0.12f);
        for (int foot : {kFootR, kFootL}) CHECK(std::abs(point(b[size_t(foot)], {}).z - 0.13f) < 0.1f);
      }
    for (const char* bad : {"", "part nowhere armor 1 1 1\n", "part root cheese 1 1 1\n", "part root armor 1 1 1\nring 0 0 0 1 1\n", "ring 0 0 0 1 1\n",
                            "part root armor 1 1 1\nring 0 0 0 1 -1\nring 0 0 1 1 1\n"}) {
      bool threw = false;
      std::istringstream in(bad);
      try { parseModel(in, "t"); } catch (const std::runtime_error&) { threw = true; }
      CHECK(threw);
    }
  }
  return finish("lighting");
}
