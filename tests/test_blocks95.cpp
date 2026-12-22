// The 1995 movement: rules on a small made-up map, then, when PREY_ASSET_ROOT is set,
// walks through the real map whose end points were worked out by PREY.EXE's own code.
#include <cstdlib>
#include <iostream>

#include "../engine/core/world.hpp"
#include "../engine/render_soft95/prototype_adapter.hpp"
#include "check.hpp"
using namespace prey;

// Open space above a floor at z = 0 and in front of a wall at x = 0.
static Blocks95 corner() {
  Blocks95 b;
  b.nodes.push_back({{0, 0, 1}, 0, 1, -1, 0});
  b.nodes.push_back({{1, 0, 0}, 0, -1, -1, 1});
  b.blocks = {{0}, {1}};
  return b;
}

static V3 walk(const Blocks95& b, V3 eye, V3 each, int updates) {
  for (int i = 0; i < updates; ++i) {
    V3 v = each;
    b.move(eye, v);
  }
  return eye;
}

int main() {
  Blocks95 b = corner();
  V3 v{300, 0, 0}, eye{20000, 0, 20000};
  b.move(eye, v);
  CHECK(eye.x == 20300 && v.x == 300);  // nothing near: untouched
  v = {-6000, 0, 0};
  b.move(eye, v);
  CHECK(std::abs(eye.x - 19700) < 0.1f);  // at most 600 an update
  V3 end = walk(b, {5000, 0, 20000}, {-300, 300, 0}, 100);
  CHECK(end.x > 1800 && end.x < 2101);             // the head keeps its 1800 from the wall
  CHECK(end.y > 20000 && end.y < 30000 * 0.75f);   // and slides along it at 70%
  end = walk(b, {20000, 0, 12000}, {0, 0, -300}, 100);
  CHECK(end.z > 10200 && end.z < 10501);           // the feet, 10000 below the eye, keep 200

  // Started inside a wall's reach, sliding along it frees nothing: you stick. Just outside, you do not.
  CHECK(walk(b, {1700, 0, 20000}, {0, 300, 0}, 5).y == 0);
  CHECK(walk(b, {1801, 0, 20000}, {0, 300, 0}, 5).y == 1500);

  // Through World: 100 updates a second, whatever the frame rate.
  auto proto = std::make_shared<Prototype95>();
  proto->blocks = b;
  auto world = [&] {
    Map m;
    m.sectors.push_back({"m", "slate", {{-100, -100, -100}, {100, 100, 100}}, {0, 0, 1}});
    m.spawnSector = 0;
    m.spawnEye = V3{20480, 0, 20480} * (1 / Prototype95::kExactUnits);
    m.prototype = proto;
    m.exact95 = true;
    return World(std::move(m));
  };
  for (int rate : {30, 144}) {
    World w = world();
    for (int i = 0; i < rate; ++i) w.step(1.0f / float(rate), {1, 0});
    CHECK(std::abs(w.player.eye.x * 1024 - 50480) < 601);
  }
  World w = world();
  w.gravity95 = true;
  for (int i = 0; i < 600; ++i) w.step(0.01f, {});
  float standing = w.player.eye.z * 1024;
  CHECK(standing > 10200 && standing < 10801);
  w.jump95();
  for (int i = 0; i < 5; ++i) w.step(0.01f, {});
  CHECK(w.player.eye.z * 1024 > standing + 1000);
  w = world();
  w.ghost95 = true;
  for (int i = 0; i < 200; ++i) w.step(0.01f, {-1, 0});
  CHECK(w.player.eye.x < 0);  // straight through the wall

  const char* root = std::getenv("PREY_ASSET_ROOT");
  if (!root) {
    std::cout << "PREY_ASSET_ROOT not set: walks in the original map NOT checked\n";
    return finish("blocks95");
  }
  Map m = loadPrototypeMap(root);
  auto zUp = [](V3 p) { return V3{p.x, -p.z, p.y}; };
  // Eye, step per update, and the eye after 120 updates, as PlayerTryMove_ has it. Y is up here.
  const V3 walks[][3] = {
      {{-150.30f, 79941.04f, 69164.16f}, {350, 90, -350}, {41849.70f, 90741.04f, 27164.16f}},
      {{-156000.75f, 9778.81f, -214126.23f}, {-350, 200, 200}, {-160900.75f, 27418.81f, -196486.23f}},
      {{20263.37f, 47007.60f, -42560.20f}, {-200, -350, 90}, {20263.37f, 47007.60f, -42560.20f}},
      {{69819.15f, 93004.13f, -87029.95f}, {350, 90, -200}, {69819.15f, 93407.34f, -87729.95f}},
      {{91343.79f, 30694.46f, -133169.73f}, {-350, 90, 90}, {58198.79f, 39115.14f, -126692.25f}},
      {{163458.09f, 25043.04f, -228334.59f}, {-200, 350, 200}, {142158.09f, 51293.04f, -207034.59f}},
      {{-155967.62f, 8978.03f, -211967.44f}, {350, 350, 200}, {-152467.62f, 35998.04f, -196527.44f}},
      {{-139618.67f, -6154.10f, 61083.56f}, {200, 200, -200}, {-121858.67f, -2954.10f, 43323.56f}},
      {{157700.50f, 25612.83f, -152962.31f}, {-200, 200, 90}, {133700.50f, 49612.83f, -142162.31f}},
      {{151366.53f, 28693.15f, -123090.01f}, {300, 90, 300}, {161866.53f, 35742.95f, -110910.01f}},
      {{37919.80f, 30694.46f, -132294.19f}, {-200, -200, 200}, {23359.80f, 32185.02f, -120306.70f}},
  };
  for (const auto& t : walks) {
    V3 got = walk(m.prototype->blocks, zUp(t[0]), zUp(t[1]), 120);
    CHECK(length(got - zUp(t[2])) < 5);
  }

  // The same map as ground for the 1997-98 game: its brushes fill exactly the solid space.
  // (One of the 676 solids has no thickness.)
  Map game = loadPrototypeMap(root, false);
  CHECK(game.brushes.size() >= 675 && !game.exact95);
  const Blocks95& tree = game.prototype->blocks;
  const Box& room = game.sectors[0].box;
  uint32_t seed = 7;
  auto pick = [&](float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * float(seed >> 8) / 16777216.0f;
  };
  int wrong = 0;
  for (int i = 0; i < 40000; ++i) {
    V3 p{pick(room.min.x, room.max.x), pick(room.min.y, room.max.y), pick(room.min.z, room.max.z)};
    bool filled = false;
    for (size_t k = 0; k < 675; ++k) filled = filled || penetrates(game.brushes[k].solid, {}, p, 0);
    wrong += filled != (tree.touching(p * game.prototype->units, 0) >= 0);
  }
  CHECK(wrong == 0);
  // This floor is drawn but not solid in the 1995 data. The newer game must not drop you.
  CHECK(tree.touching(V3{20.3f, 24.7f, 3.0f} * game.prototype->units, 0) < 0);
  World upgraded(game);
  upgraded.player.eye = {20.3f, 24.7f, 5.2f};
  for (int i = 0; i < 240; ++i) upgraded.step(1 / 120.0f, {});
  CHECK(upgraded.player.grounded && std::abs(upgraded.player.feet().z - 3.072f) < 0.01f);

  // The shipped level on top of it: guards stand on real floors, and its portals work.
  World play(loadMap(PREY_MAP_DIR "/demo4_97.p98map", [&] { return loadPrototypeMap(root, false); }));
  for (int i = 0; i < 240; ++i) play.step(1 / 120.0f, {});
  CHECK(play.guards.size() == 7 && play.rips.size() == 2 && !play.playerDead());
  for (const Guard& g : play.guards) CHECK(g.grounded && g.state == Guard::kStasis);
  const Rip in = play.rips[0], out = play.rips[1];
  // Its opening is round: the corners of the square around it are closed.
  CHECK(in.rings && in.opensAt(in.frame.center + in.frame.up * (in.half * 0.95f)));
  CHECK(!in.opensAt(in.frame.center + (in.frame.up + in.frame.right) * (in.half * 0.8f)));
  // Strips shine into the room, not from inside its walls.
  CHECK(play.map.relit && play.map.strips.size() > 40 && play.map.mirrors.size() == 2);
  for (const Light& l : play.map.lights)
    for (const Brush& b : play.map.brushes) CHECK(!penetrates(b.solid, {}, l.position, 0));
  play.player.eye = in.frame.center + in.frame.normal * 1.5f;
  play.player.eye.z = in.frame.center.z - in.half + kEyeHeight + 0.05f;
  play.player.yaw = std::atan2(-in.frame.normal.y, -in.frame.normal.x);
  for (int i = 0; i < 180; ++i) play.step(1 / 120.0f, {1, 0});
  CHECK(play.portalCrossings == 1 && length(play.player.eye - out.frame.center) < 4);
  // One shot must not wake the whole station.
  play.restart();
  play.player.eye = {26.4f, 30.0f, 4.8f};
  play.fire();
  int awake = 0;
  for (const Guard& g : play.guards) awake += g.state != Guard::kStasis;
  CHECK(awake == 1);
  return finish("blocks95");
}
