#include <algorithm>
#include <map>
#include <sstream>

#include "../engine/core/world.hpp"
#include "check.hpp"
using namespace prey;

// Timings in the geometry tests assume these speeds, not the game's own.
struct QuickWorld : World {
  explicit QuickWorld(Map m) : World(std::move(m)) {
    movement.run = 4;
    movement.gravity = 14;
    movement.jumpHeight = 0.7557f;
  }
};

static const std::string maps = PREY_MAP_DIR;
static Map parse(const std::string& body) {
  std::istringstream in("version 1\n" + body);
  return parseMap(in, "test");
}
static bool saw(const World& w, const std::string& e) {
  return std::find(w.events.begin(), w.events.end(), e) != w.events.end();
}
static void run(World& w, float seconds, Input in) {
  for (int i = 0; i < int(seconds * 60); ++i) w.step(1 / 60.f, in);
}
static void place(World& w, const std::string& sector, V3 feet, float yaw) {
  w.player.sector = w.map.findSector(sector);
  w.player.frame = {};
  w.player.eye = feet + V3{0, 0, kEyeHeight};
  w.player.velocity = {};
  w.player.yaw = yaw;
}
// The eye is in the room, and the body is too except where it is in a doorway
// that it fits. Nothing overlaps an intact wall.
static bool legal(const World& w) {
  const float e = 3e-3f;
  const Box& room = w.map.sectors[w.player.sector].box;
  Box b = w.player.body();
  for (int i = 0; i < 3; ++i) {
    if (w.player.eye[i] < room.min[i] - e || w.player.eye[i] > room.max[i] + e) return false;
    for (bool maxSide : {false, true}) {
      if (maxSide ? b.max[i] <= room.max[i] + e : b.min[i] >= room.min[i] - e) continue;
      bool doorway = false;
      for (const Portal& p : w.map.portals) {
        if (p.from != w.player.sector || p.axis != i || p.maxSide != maxSide) continue;
        bool in = true;
        for (int k = 0; k < 3; ++k)
          if (k != i && (b.min[k] < p.frame.center[k] - p.half - e || b.max[k] > p.frame.center[k] + p.half + e)) in = false;
        doorway |= in;
      }
      if (!doorway) return false;
    }
  }
  for (int i = 0; i < 3; ++i) { b.min[i] += e; b.max[i] -= e; }
  for (size_t i = 0; i < w.map.walls.size(); ++i)
    if (w.wallHealth[i] > 0 && w.map.walls[i].sector == w.player.sector && overlaps(b, w.map.walls[i].box)) return false;
  Box shape{w.player.body().min - w.player.eye, w.player.body().max - w.player.eye};
  for (const Brush& brush : w.map.brushes)
    if (brush.sector == w.player.sector && penetrates(brush.solid, shape, w.player.eye, e)) return false;
  return true;
}

static void testMaps() {
  for (const char* n : {"/e3_97.p98map", "/ch01_earth_opening.p98map", "/portal_lab.p98map", "/gravity_lab.p98map", "/service_deck.p98map", "/rip_lab.p98map", "/combat_lab.p98map"}) {
    Map m = loadMap(maps + n);
    for (size_t i = 0; i < m.portals.size(); ++i) CHECK(m.portals[m.portals[i].link].link == int(i));
  }
  const std::string room = "sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 30 10 4\n";
  CHECK_THROWS(parse("bogus 1\n"), "test:2: unknown entity bogus");
  CHECK_THROWS(parse(room), "no spawn");
  CHECK_THROWS(parse(room + "spawn a 50 1 1\n"), "outside its sector");
  CHECK_THROWS(parse(room + "spawn a 1 1 1 0 9\n"), "trailing");
  CHECK_THROWS(parse(room + "light a 1 1 1 1 x 1 5\n"), "expected number");
  CHECK_THROWS(parse(room + "spawn a 1 1 1\nportal p a b 10 5 1 0 1 0 0 0 1 0 2\n"), "no return portal");
  CHECK_THROWS(parse(room + "portal p a b 9 5 1 0 1 0 0 0 1 0 2\n"), "must lie on the face");
  CHECK_THROWS(parse(room + "portal p a b 10 5 1 0 -1 0 0 0 1 0 2\n"), "must lie on the face");
  CHECK_THROWS(parse(room + "portal p a b 10 9.5 1 0 1 0 0 0 1 0 2\n"), "extends past");
  CHECK_THROWS(parse(room + "portal p a b 5 5 0 1 0 0 0 1 0 0 2\n"), "must lie on the face");
  CHECK_THROWS(parse(room + "portal p a b 5 5 0 1 0 0 1 0 0 0 2\n"), "perpendicular unit axes");
  CHECK_THROWS(parse(room + "portal p a b 5 5 0 0 1 0 1 0 0 0 2\nportal q a b 6 5 0 0 1 0 1 0 0 0 2\n"), "overlaps portal p");
  CHECK_THROWS(loadMap("/nonexistent"), "cannot open");
}

static void testMovement() {
  QuickWorld w(loadMap(maps + "/e3_97.p98map"));
  V3 start = w.player.feet();
  run(w, 2, {});
  CHECK(length(w.player.feet() - start) < 1e-3f);  // idle means idle

  // Facing +x, strafing right is -y; moving the mouse right turns right.
  run(w, 0.2f, {0, 1, false});
  CHECK(w.player.feet().y < start.y - 0.1f);
  float yaw = w.player.yaw;
  w.look(100, 0);
  CHECK(w.player.yaw < yaw);

  // Walls stop the body, and motion along the wall continues.
  place(w, "room_a", {5, 8, 0}, 0.785398f);
  run(w, 1.5f, {1, 0, false});
  CHECK_NEAR(w.player.feet().y, 10 - kPlayerRadius, 1e-3);
  CHECK(w.player.feet().x > 7);

  place(w, "room_a", {5, 5, 0}, 0);
  w.step(1 / 60.f, {});
  float peak = 0;
  for (int i = 0; i < 90; ++i) { w.step(1 / 60.f, {0, 0, i == 0}); peak = std::max(peak, w.player.feet().z); }
  CHECK(peak > 0.6f && peak < 0.9f);
  CHECK_NEAR(w.player.feet().z, 0, 1e-3);
}

static void testPortals() {
  QuickWorld w(loadMap(maps + "/e3_97.p98map"));
  place(w, "room_a", {8, 4.3f, 0}, 0);
  run(w, 2, {1, 0, false});
  CHECK(w.portalCrossings == 1 && saw(w, "portal a"));
  CHECK(w.map.sectors[w.player.sector].name == "room_b");
  CHECK_NEAR(w.player.feet().y, 4.3, 1e-3);
  run(w, 3, {-1, 0, false});  // and back out the way we came
  CHECK(w.portalCrossings == 2 && w.map.sectors[w.player.sector].name == "room_a");

  // Beside the aperture the wall is solid.
  place(w, "room_a", {8, 7, 0}, 0);
  run(w, 2, {1, 0, false});
  CHECK(w.portalCrossings == 2);
  CHECK_NEAR(w.player.feet().x, 10 - kPlayerRadius, 1e-3);

  // While standing in the doorway the jambs block sideways motion.
  place(w, "room_a", {9.95f, 4, 0}, 0);
  run(w, 1, {0, 1, false});
  CHECK_NEAR(w.player.feet().y, 3 + kPlayerRadius, 1e-3);
  CHECK_NEAR(w.player.feet().x, 9.95, 1e-3);

  // A right-angle portal turns position, view and velocity together.
  QuickWorld lab(loadMap(maps + "/portal_lab.p98map"));
  place(lab, "hall", {6, 4, 0}, 1.5707963f);
  run(lab, 1, {1, 0, false});
  CHECK(lab.map.sectors[lab.player.sector].name == "vault");
  CHECK(length(lab.player.forward() - V3{1, 0, 0}) < 1e-4f);
  CHECK_NEAR(lab.player.feet().y, 4, 1e-2);
  CHECK(lab.player.velocity.x > 3.5f);

  // Self-linked hall: walking straight loops forever.
  place(lab, "hall", {6, 3, 0}, 0);
  int before = lab.portalCrossings;
  run(lab, 12, {1, 0, false});
  CHECK(lab.portalCrossings - before == 4);

  // Random walks through every map never leave the rooms.
  unsigned seed = 1;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 16) / 65535.f; };
  for (const char* n : {"/e3_97.p98map", "/ch01_earth_opening.p98map", "/portal_lab.p98map", "/gravity_lab.p98map", "/service_deck.p98map", "/rip_lab.p98map", "/combat_lab.p98map"}) {
    QuickWorld r(loadMap(maps + n));
    bool ok = true;
    int ups = 0;
    bool crossed = false;
    Input in;
    for (int i = 0; i < 60000 && ok; ++i) {
      if (i % 97 == 0) { r.player.pitch = -rnd(); r.throwMine(); }
      if (i % 41 == 0) r.pullTrigger();
      if (r.playerDead() && r.time - r.diedTime > 1) r.restart();
      if (i % 20 == 0) in = {rnd() * 2 - 0.6f, rnd() * 2 - 1, rnd() < 0.2f};
      r.look((rnd() - 0.5f) * 120, 0);
      r.step(rnd() * 0.05f, in);
      ok = legal(r);
      crossed |= r.portalCrossings > 0;
      ups |= 1 << (r.player.up().x > .5f ? 0 : r.player.up().x < -.5f ? 1 : r.player.up().y > .5f ? 2 : r.player.up().y < -.5f ? 3 : r.player.up().z > .5f ? 4 : 5);
    }
    CHECK(ok);
    CHECK(crossed);
    CHECK((ups != 1 << 4) == (n == std::string("/gravity_lab.p98map") || n == std::string("/service_deck.p98map")));
  }
}

static bool near(V3 a, V3 b, float eps = 1e-3f) { return length(a - b) < eps; }

static void testGravity() {
  QuickWorld w(loadMap(maps + "/gravity_lab.p98map"));
  auto room = [&] { return w.map.sectors[w.player.sector].name; };

  // Walk through the lobby wall: out of the tower floor, standing on its wall.
  place(w, "lobby", {8, 5, 0}, 0);
  run(w, 1.5f, {1, 0, false});
  CHECK(room() == "tower" && saw(w, "gravity -x"));
  CHECK(near(w.player.up(), {1, 0, 0}) && near(w.player.heading(), {0, 0, 1}));
  CHECK_NEAR(w.player.feet().x, 20, 1e-3);
  CHECK(w.player.eye.z > 2 && w.player.grounded);
  // Strafe and jump follow the new orientation.
  V3 at = w.player.eye;
  run(w, 0.3f, {});
  at = w.player.eye;
  run(w, 0.3f, {0, 1, false});
  CHECK(w.player.eye.y > at.y + 0.3f && std::abs(w.player.eye.x - at.x) < 1e-3f);
  w.step(1 / 60.f, {0, 0, true});
  run(w, 0.2f, {});
  CHECK(w.player.feet().x > 20.4f);
  // Walking back restores ordinary gravity.
  run(w, 1, {});
  w.player.eye.y = 5;
  run(w, 3, {-1, 0, false});
  CHECK(room() == "lobby" && near(w.player.up(), {0, 0, 1}));
  CHECK_NEAR(w.player.feet().z, 0, 1e-3);

  // Step over the hole: fall in, then sideways across the tower to the far wall.
  w.events.clear();
  place(w, "lobby", {3, 6, 0}, 1.5707963f);
  run(w, 0.45f, {1, 0, false});
  run(w, 3, {});
  CHECK(room() == "tower" && saw(w, "portal drop_in") && saw(w, "gravity -x"));
  CHECK_NEAR(w.player.feet().x, 20, 1e-3);
  CHECK(w.player.grounded && w.player.eye.z > 5.5f);

  // The endless fall keeps a bounded speed and ends when you steer out of it.
  place(w, "shaft", {44, 4, 3}, 0);
  int before = w.portalCrossings;
  run(w, 6, {});
  CHECK(w.portalCrossings - before > 8);
  CHECK(length(w.player.velocity) <= 22.01f);
  run(w, 4, {1, 0, false});
  CHECK(room() == "shaft" && w.player.grounded);
  CHECK_NEAR(w.player.feet().z, 0, 1e-3);
  RayHit down = w.trace(w.map.findSector("shaft"), {44, 4, 3}, {0, 0, -1});
  CHECK(down.portalsCrossed == 16);

  // A room shallower than the player: they end up standing in the hole.
  QuickWorld shallow(parse("sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 21 10 4\ngravity b 1 0 0\nspawn a 5 5 1.7\n"
                      "portal p a b 5 5 0 0 1 0 1 0 0 0 2\nportal q b a 20 5 1 0 -1 0 0 0 1 0 2\n"));
  run(shallow, 2, {});
  CHECK(shallow.portalCrossings == 0 && shallow.player.grounded);
  CHECK_NEAR(shallow.player.eye.z, kEyeHeight - 1, 1e-3);

  // Something solid just past a portal stops the body before the eye crosses.
  QuickWorld blocked(parse("sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 30 10 4\nspawn a 5 5 1.7\n"
                      "portal p a b 10 5 1 0 1 0 0 0 1 0 2\nportal q b a 20 5 1 0 -1 0 0 0 1 0 2\n"
                      "destructible_wall b plug 20.2 3 0 21 7 3\n"));
  run(blocked, 3, {1, 0, false});
  CHECK_NEAR(blocked.player.eye.x, 10.2 - kPlayerRadius, 1e-3);
  CHECK(blocked.portalCrossings == 0);
  for (int i = 0; i < 3; ++i) blocked.fire();
  run(blocked, 1, {1, 0, false});
  CHECK(blocked.portalCrossings == 1);
}

static void testBrushes() {
  Solid cube = makeSolid(Box{{0, 0, 0}, {1, 1, 1}});
  Hit h = sweep(cube, {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}, {-2, .5f, .5f}, {4, 0, 0});
  CHECK_NEAR(h.t, 1.5 / 4, 1e-5);
  CHECK(near(h.normal, {-1, 0, 0}));
  CHECK(sweep(cube, {}, {-2, 1.5f, .5f}, {4, 0, 0}).t == 1);
  // Boxes have a shortcut that must agree with the general case.
  Box plainCube{{0, 0, 0}, {1, 1, 1}};
  unsigned seed = 7;
  auto rnd = [&](float lo, float hi) { seed = seed * 1664525u + 1013904223u; return lo + (hi - lo) * float(seed >> 16) / 65535.f; };
  int hits = 0;
  bool same = true;
  for (int i = 0; i < 20000; ++i) {
    V3 from{rnd(-2, 3), rnd(-2, 3), rnd(-2, 3)}, along{rnd(-3, 3), rnd(-3, 3), rnd(-3, 3)};
    float r = i % 3 ? rnd(0, .5f) : 0;
    Hit p = sweep(cube, {{-r, -r, -r}, {r, r, r}}, from, along), q = sweep(plainCube, {{-r, -r, -r}, {r, r, r}}, from, along);
    hits += p.t < 1;
    same = same && std::abs(p.t - q.t) < 1e-4f;
  }
  CHECK(same && hits > 1000);
  // A box corner meets a diamond's edge exactly, with no invisible border.
  float q = 0.70710678f;
  Solid diamond = makeSolid({{{q, q, 0}, q}, {{-q, q, 0}, q}, {{q, -q, 0}, q}, {{-q, -q, 0}, q}, {{0, 0, 1}, 1}, {{0, 0, -1}, 0}});
  CHECK_NEAR(sweep(diamond, {{-.5f, -.5f, .2f}, {.5f, .5f, .4f}}, {-4, 0, 0}, {8, 0, 0}).t, 2.5 / 8, 1e-5);
  CHECK_NEAR(diamond.bounds.max.x, 1, 1e-5);

  // A long box passes a tetrahedron's slanted edge, which only an edge bevel allows.
  float k = 0.57735027f;
  Solid tetra = makeSolid({{{-1, 0, 0}, 0}, {{0, -1, 0}, 0}, {{0, 0, -1}, 0}, {{k, k, k}, k}});
  Box rod{{-.1f, -3, -.1f}, {.1f, .5f, .1f}};
  CHECK(sweep(tetra, rod, {3, 0, .9f}, {-2.1f, 0, 0}).t == 1);
  CHECK_NEAR(sweep(tetra, rod, {3, 0, .9f}, {-3, 0, 0}).t, 2.7 / 3, 1e-4);

  const std::string room = "sector a green 0 0 0 20 10 4\nspawn a 2 5 1.7\n";
  CHECK_THROWS(parse(room + "brush a 1 0 0 2 auto -1 0 0 -3 auto\n"), "not convex");
  CHECK_THROWS(parse(room + "brush a 1 0 0 3 auto 0 1 0 1 auto 0 0 1 1 auto\n"), "not closed");
  CHECK_THROWS(parse(room + "brush a 1 0 0 3 lava\n"), "unknown material");
  const std::string box = " auto -1 0 0 -4 auto 0 1 0 9 auto 0 -1 0 -1 auto 0 0 -1 0 auto 0 0 1 ";
  auto block = [&](const char* height) { return "brush a 1 0 0 8" + box + height + " auto\n"; };
  CHECK_THROWS(parse(block("1") + room), "unknown sector");
  CHECK_THROWS(parse("sector a green 0 0 0 20 10 4\nspawn a 5 5 0.5\n" + block("1")), "spawn is inside");

  // A 0.4 m ledge is walked up and down again; a 0.6 m one needs a jump.
  QuickWorld low(parse(room + block("0.4")));
  run(low, 1, {1, 0, false});
  CHECK_NEAR(low.player.feet().z, 0.4, 2e-3);
  CHECK(low.player.grounded);
  run(low, 2, {1, 0, false});
  CHECK(low.player.feet().x > 9);
  CHECK_NEAR(low.player.feet().z, 0, 2e-3);
  QuickWorld high(parse(room + block("0.6")));
  run(high, 2, {1, 0, false});
  CHECK_NEAR(high.player.feet().x, 4 - kPlayerRadius, 2e-3);
  high.step(1 / 60.f, {1, 0, true});
  run(high, 0.7f, {1, 0, false});
  CHECK_NEAR(high.player.feet().z, 0.6, 2e-3);

  // Slopes: 30 degrees is walked at full speed and does not slide, 60 is a wall.
  auto wedge = [&](float degrees) {
    float a = degrees * 0.01745329f;
    std::ostringstream m;
    m.precision(9);
    m << room << "brush a " << -std::sin(a) << " 0 " << std::cos(a) << " " << -std::sin(a) * 4
      << " auto 1 0 0 8 auto 0 1 0 10 auto 0 -1 0 0 auto 0 0 -1 0 auto\n";
    return parse(m.str());
  };
  QuickWorld ramp(wedge(30));
  run(ramp, 1.3f, {1, 0, false});
  float x = ramp.player.feet().x;
  CHECK(x > 6.2f && ramp.player.grounded);
  CHECK_NEAR(ramp.player.feet().z, (x + kPlayerRadius - 4) * std::tan(0.5235988f), 5e-3);
  run(ramp, 0.5f, {});
  V3 rest = ramp.player.eye;
  run(ramp, 2, {});
  CHECK(near(ramp.player.eye, rest));
  bool airborne = false;
  for (int i = 0; i < 60; ++i) {
    ramp.step(1 / 60.f, {-1, 0, false});
    airborne |= !ramp.player.grounded;
  }
  CHECK(!airborne);
  QuickWorld steep(wedge(60));
  run(steep, 3, {1, 0, false});
  CHECK(steep.player.feet().x < 4 && steep.player.feet().z < 0.01f);
  steep.player.eye = {5, 5, 3.7f};
  steep.player.velocity = {};
  run(steep, 3, {});
  CHECK_NEAR(steep.player.feet().z, 0, 5e-3);  // slid off

  // The sample level: up the stairs, over the balcony, through the portal.
  QuickWorld d(loadMap(maps + "/service_deck.p98map"));
  run(d, 1.2f, {1, 0, false});
  CHECK(d.player.feet().x > 6);
  run(d, 4, {1, 0, false});
  CHECK(d.player.feet().x < 9 && d.player.feet().x > 8.4f);  // through the doorway, stopped by the ramp's flank
  place(d, "deck", {18.2f, 1, 0}, 1.5707963f);
  float peakLag = 0;
  for (int i = 0; i < 150; ++i) {
    d.step(1 / 60.f, {1, 0, false});
    peakLag = std::max(peakLag, d.player.stepLag);
  }
  CHECK_NEAR(d.player.feet().z, 2.5, 2e-3);
  CHECK(peakLag > 0.1f && saw(d, "trigger balcony_reached"));
  run(d, 1, {});
  CHECK_NEAR(d.player.stepLag, 0, 1e-3);
  place(d, "deck", {10, 1, 0}, 1.5707963f);
  run(d, 2.5f, {1, 0, false});
  CHECK_NEAR(d.player.feet().z, 2.5, 2e-3);  // the ramp leads there too
  place(d, "deck", {12, 11, 2.5f}, 1.5707963f);
  RayHit shot = d.fire();
  CHECK(d.map.walls.size() == 1 && shot.wall == -1);  // eye level is above the barricade
  d.player.pitch = -0.45f;
  for (int i = 0; i < 3; ++i) d.fire();
  CHECK(saw(d, "destroyed barricade"));
  run(d, 1.2f, {1, 0, false});
  CHECK(d.map.sectors[d.player.sector].name == "nest" && near(d.player.up(), {0, 1, 0}));
  RayHit under = d.trace(d.map.findSector("deck"), {14, 10, 1}, {0, 0, 1});
  CHECK_NEAR(under.position.z, 2.25, 1e-3);
  CHECK(near(under.normal, {0, 0, -1}));
}

// The documented gaits, in feet per second, and the 4 ft jump.
static void testDocumentedMovement() {
  auto gait = [](Input in) {
    World w(loadMap(maps + "/service_deck.p98map"));
    place(w, "deck", {2, 8, 0}, -1.5707963f);
    run(w, 1, in);
    return length(w.player.velocity) / 0.3048f;
  };
  CHECK_NEAR(gait({1, 0, false, true, false}), 3, 0.05);
  CHECK_NEAR(gait({1, 0, false, false, false}), 6, 0.05);
  CHECK_NEAR(gait({1, 0, false, false, true}), 10, 0.05);
  World w(loadMap(maps + "/service_deck.p98map"));
  w.step(1 / 60.f, {});
  float peak = 0;
  for (int i = 0; i < 90; ++i) { w.step(1 / 60.f, {0, 0, i == 0}); peak = std::max(peak, w.player.feet().z); }
  CHECK_NEAR(peak / 0.3048f, 4, 0.1);

  place(w, "deck", {12, 11, 2.5f}, 1.5707963f);
  w.player.pitch = -0.45f;
  w.step(1 / 60.f, {1, 0, false, false, true});
  w.fire();
  CHECK(w.wallHealth[0] == w.map.walls[0].health);  // no firing while sprinting
  w.step(1 / 60.f, {});
  w.fire();
  CHECK(w.wallHealth[0] == w.map.walls[0].health - 1);

  const std::string turned = "sector a green 0 0 0 10 10 4\nsector b blue 20 0 0 30 10 4\nspawn a 5 5 1.7\n"
                             "portal p a b 10 5 1 0 1 0 0 0 1 0 2\nportal q b a 25 1 0 0 1 0 1 0 0 0 2\n";
  CHECK_THROWS(parse(turned), "not the next room's gravity");
  CHECK(parse(turned + "gravity b -1 0 0\n").portals.size() == 2);
  CHECK_THROWS(parse(turned + "gravity b -1 -1 0\n"), "along one world axis");
}

static void testRips() {
  const std::string rooms = "sector a green 0 0 0 12 10 4\nsector b blue 20 0 0 32 10 4\nspawn a 2 5 1.7\n";
  const std::string pair = "rip p q a 5 5 0 0 2\nrip q p b 26 5 0 90 2\n";
  CHECK_THROWS(parse(rooms + "rip p q a 5 5 0 0 2\n"), "targets it back");
  CHECK_THROWS(parse(rooms + "rip p p a 5 5 0 0 2\n"), "targets it back");
  CHECK_THROWS(parse(rooms + "rip p q a 5 5 0 0 1.5\n"), "at least 2");
  CHECK_THROWS(parse(rooms + pair + "rip_motion p 0 0 1 4 0\n"), "up or down");
  CHECK_THROWS(parse(rooms + pair + "rip_motion p 0 4.5 0 4 0\n"), "outside its sector");
  CHECK_THROWS(parse(rooms + "rip p q a 0.5 5 0 0 2\nrip q p b 26 5 0 90 2\nrip_motion p 0 0 0 0 10\n"), "outside its sector");

  // Walking +x into p comes out of q against its normal, so heading -y.
  QuickWorld w(parse(rooms + pair));
  place(w, "a", {3, 5.4f, 0}, 0);
  run(w, 1, {1, 0, false});
  CHECK(w.player.sector == 1 && w.portalCrossings == 1 && saw(w, "rip p"));
  CHECK(near(w.player.forward(), {0, -1, 0}, 1e-3f) && w.player.eye.y < 5);
  CHECK_NEAR(w.player.eye.x, 26 + 0.4, 1e-3);  // 0.4 to the left stays 0.4 to the left
  CHECK(w.player.velocity.y < -3.5f);
  // Straight back in: out of p again, against its normal.
  w.player.yaw += 3.1415927f;
  run(w, 1.5f, {1, 0, false});
  CHECK(w.player.sector == 0 && near(w.player.forward(), {-1, 0, 0}, 1e-3f));
  // From behind there is nothing: walking -x goes straight past it, and shots do too.
  int before = w.portalCrossings;
  place(w, "a", {7, 5, 0}, 3.1415927f);
  CHECK(w.trace(0, w.player.eye, {-1, 0, 0}).portalsCrossed == 0);
  CHECK(w.trace(0, {3, 5, 1.7f}, {1, 0, 0}).portalsCrossed == 1);
  run(w, 2, {1, 0, false});
  CHECK(w.player.sector == 0 && w.portalCrossings == before && w.player.eye.x < 4);
  // Beside the opening nothing happens.
  int crossings = w.portalCrossings;
  place(w, "a", {3, 7, 0}, 0);
  run(w, 1.5f, {1, 0, false});
  CHECK(w.portalCrossings == crossings && w.player.sector == 0 && w.player.eye.x > 8);

  // Without standing room behind the exit it acts as a wall; a low ledge is climbed.
  QuickWorld shut(parse(rooms + pair + "destructible_wall b plug 24 4.5 0 28 5.5 3\n"));
  place(shut, "a", {3, 5, 0}, 0);
  run(shut, 2, {1, 0, false});
  CHECK(shut.player.sector == 0 && shut.portalCrossings == 0);
  CHECK_NEAR(shut.player.eye.x, 5, 0.05);
  QuickWorld ledge(parse(rooms + pair + "destructible_wall b slab 24 2 0 28 5.5 0.3\n"));
  place(ledge, "a", {3, 5, 0}, 0);
  run(ledge, 0.7f, {1, 0, false});
  CHECK(ledge.player.sector == 1);
  CHECK_NEAR(ledge.player.feet().z, 0.3, 3e-3);

  // A drifting rip carries a standing player along when it meets them with its open side.
  QuickWorld drift(parse(rooms + "rip p q a 5 5 0 180 2\nrip q p b 26 5 0 90 2\nrip_motion p 5 0 0 4 0\n"));
  place(drift, "a", {8, 5, 0}, 0);
  run(drift, 1.9f, {});
  CHECK(drift.portalCrossings == 1 && drift.player.sector == 1);
  // A spinning one sweeps over a player beside its axis.
  QuickWorld spin(parse(rooms + "rip p q a 5 5 0 180 2\nrip q p b 26 5 0 90 2\nrip_motion p 0 0 0 0 90\n"));
  place(spin, "a", {5.6f, 5, 0}, 0);
  run(spin, 0.9f, {});
  CHECK(spin.portalCrossings == 0);
  run(spin, 0.2f, {});
  CHECK(spin.portalCrossings == 1 && spin.player.sector == 1);

  // Between rooms with different gravity the player lands upright.
  QuickWorld turn(parse("sector a green 0 0 0 12 10 4\nsector b blue 20 0 0 32 10 10\ngravity b -1 0 0\nspawn a 2 5 1.7\n"
                        "rip p q a 5 5 0 0 2\nrip q p b 20 5 5 0 2\n"));
  place(turn, "a", {3, 5, 0}, 0);
  run(turn, 1, {1, 0, false});
  CHECK(turn.player.sector == 1 && near(turn.player.up(), {1, 0, 0}) && turn.player.grounded);
  CHECK_NEAR(turn.player.feet().x, 20, 2e-3);
}

static void testMines() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 10 6 1.7\n";
  auto toss = [](World& w, float yaw, float pitch) {
    w.player.yaw = yaw;
    w.player.pitch = pitch;
    w.throwMine();
    run(w, 1.5f, {});
  };
  QuickWorld w(parse(room));
  toss(w, 0, -0.4f);
  CHECK(w.mines.size() == 1 && w.mines[0].armed && w.rips.empty() && saw(w, "mine armed"));
  toss(w, 3.1415927f, -0.4f);
  CHECK(w.mines.size() == 2 && w.mines[1].armed && w.rips.empty() && !w.minesOpen());  // they wait
  w.throwMine();
  run(w, 0.5f, {});
  CHECK(w.mines.size() == 2 && w.rips.size() == 2 && saw(w, "mines opened"));
  CHECK_NEAR(w.rips[0].half, 1, 1e-4);
  CHECK_NEAR(w.rips[0].frame.center.z, 1, 1e-3);

  // Look into one and there you are, seen from the other: shoot, and it hurts.
  w.player.yaw = 0;
  w.player.pitch = 0;
  float between = w.rips[0].frame.center.x - w.rips[1].frame.center.x;
  RayHit h = w.fire();
  CHECK(h.self && h.portalsCrossed == 1 && saw(w, "shot yourself"));
  CHECK_NEAR(h.distance, between - kPlayerRadius, 2e-2);
  CHECK(!w.trace(0, w.player.eye, {1, 0, 0}).self);  // only when asked to look for the player
  // Walking in brings you back out behind where you stood.
  run(w, 3, {1, 0, false});
  CHECK(w.portalCrossings >= 1 && w.player.sector == 0);

  // The next throw closes the pair.
  place(w, "a", {10, 3, 0}, 0);
  toss(w, 1.5707963f, -0.6f);
  CHECK(w.mines.size() == 1 && w.rips.empty() && saw(w, "mines closed"));

  // Thrown at a wall it bounces off and makes room for itself.
  QuickWorld near(parse(room));
  place(near, "a", {17, 6, 0}, 0);
  toss(near, 0, 0);
  CHECK(near.mines.size() == 1 && near.mines[0].armed && near.mines[0].position.x < 20 - 0.45f - kPlayerRadius + 0.1f);
  // No room at all: it fizzles, and the next one can be thrown.
  QuickWorld tight(parse("sector a green 0 0 0 20 1.4 5\nspawn a 10 0.7 1.7\n"));
  toss(tight, 0, -0.4f);
  CHECK(tight.mines.empty() && saw(tight, "mine fizzled"));

  // Landing right beside another rip, it moves on until there is room.
  World lab(loadMap(maps + "/rip_lab.p98map"));
  toss(lab, 0, 0);
  CHECK(lab.mines.size() == 1 && lab.mines[0].armed && !saw(lab, "mine fizzled"));

  // A mine flies through portals and lands in the next room.
  World e(loadMap(maps + "/e3_97.p98map"));
  place(e, "room_a", {8, 4, 0}, 0);
  toss(e, 0, -0.12f);
  CHECK(e.mines.size() == 1 && e.mines[0].armed && e.map.sectors[e.mines[0].sector].name == "room_b");
}

static int state(const World& w, int i = 0) { return w.guards[size_t(i)].state; }

static void testShooting() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 4 6 1.7\n";
  // Hit locations: aim at each part from the front.
  struct { float high, side; Zone zone; float damage; } parts[] = {
      {1.65f, 0, Zone::kHead, 50}, {1.2f, 0, Zone::kTorso, 25}, {0.4f, 0, Zone::kLeg, 16.25f}, {1.2f, 0.28f, Zone::kArm, 16.25f}};
  for (auto& p : parts) {
    World w(parse(room + "guard a 10 6 0 180\n"));
    V3 to = V3{10, 6 - p.side, p.high} - w.player.eye;
    w.player.yaw = std::atan2(to.y, to.x);
    w.player.pitch = std::asin(to.z / length(to));
    RayHit h = w.fire();
    CHECK(h.guard == 0 && h.zone == p.zone);
    CHECK_NEAR(w.guards[0].health, kGuardHealth - p.damage, 1e-3);
  }
  // Over the head and beside the body are misses, whichever way it faces.
  for (int yaw = 0; yaw < 360; yaw += 45) {
    World w(parse(room + "guard a 10 6 0 " + std::to_string(yaw) + "\n"));
    CHECK(w.trace(0, {4, 6, 1.9f}, {1, 0, 0}, World::kEndless, {true, false, false, -1}).guard == -1);
    CHECK(w.trace(0, {4, 6.7f, 1.2f}, {1, 0, 0}, World::kEndless, {true, false, false, -1}).guard == -1);
    CHECK(w.trace(0, {4, 6, 1.2f}, {1, 0, 0}, World::kEndless, {true, false, false, -1}).guard == 0);
  }

  // Death: it falls, stops blocking, and shots pass through.
  World w(parse(room + "guard a 10 6 0 0\n"));
  w.player.pitch = -0.08f;
  while (w.guards[0].alive()) w.fire();
  CHECK(state(w) == Guard::kDying && saw(w, "guard killed"));
  run(w, 1, {});
  CHECK(state(w) == Guard::kDead);
  CHECK(w.fire().guard == -1);
  run(w, 6, {1, 0, false});
  CHECK(w.player.eye.x > 11);
  // A living one is solid.
  World solid(parse(room + "guard a 10 6 0 0\n"));
  solid.guards[0].state = Guard::kPain;
  solid.guards[0].since = 1e6f;
  run(solid, 4, {1, 0, false});
  CHECK_NEAR(solid.player.eye.x, 10 - 2 * kPlayerRadius, 0.01);

  // The revolver: six shots at its own pace, then it reloads by itself.
  World r(parse(room));
  for (int i = 0; i < 10; ++i) r.pullTrigger();
  CHECK(r.player.rounds == 5);
  for (int i = 0; i < 5; ++i) { run(r, kShotInterval + 0.05f, {}); r.pullTrigger(); }
  CHECK(r.reloading());
  run(r, kReloadTime * 0.8f, {});
  r.pullTrigger();
  CHECK(r.player.rounds == 0);
  run(r, kReloadTime * 0.3f, {});
  CHECK(r.player.rounds == kCylinder);

  // Through a pair of mines the player's own shot costs plain damage.
  World m(parse(room));
  for (float yaw : {0.0f, 3.1415927f}) {
    m.player.yaw = yaw;
    m.player.pitch = -0.6f;
    m.throwMine();
    run(m, 1.5f, {});
  }
  m.throwMine();
  run(m, 0.5f, {});
  m.player.yaw = m.player.pitch = 0;
  CHECK(m.fire().self);
  CHECK_NEAR(m.player.health, kPlayerHealth - kShotDamage, 1e-3);
  CHECK(m.lastHurtViaPortal);
  for (int i = 0; i < 9; ++i) { run(m, 0.5f, {}); m.player.velocity = {}; if (!m.playerDead()) m.fire(); }
  CHECK(m.playerDead() || m.player.health < 50);
}

static void testGuards() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 4 6 1.7\n";
  // In plain sight: stasis, alert, attack, and the player gets hurt.
  World w(parse(room + "guard a 12 6 0 180\n"));
  CHECK(state(w) == Guard::kStasis);
  run(w, 0.2f, {});
  CHECK(state(w) == Guard::kAlert);
  run(w, 0.5f, {});
  CHECK(state(w) == Guard::kAttack && w.player.health == kPlayerHealth);  // time to react
  run(w, 4, {});
  CHECK(w.player.health < kPlayerHealth && saw(w, "hit by a bolt") && !w.lastHurtViaPortal);
  run(w, 40, {});
  CHECK(w.playerDead() && saw(w, "you died"));
  run(w, 8, {1, 0, false});
  CHECK(length(w.player.velocity) < 0.01f);  // the dead do not walk
  CHECK(w.fire().guard == -1);
  w.restart();
  CHECK(!w.playerDead() && w.player.eye.x < 4.01f && state(w) == Guard::kStasis && w.time == 0);

  // From behind: walking is silent, running up close is not, a shot always wakes it.
  auto approach = [&](Input in) {
    World s(parse(room + "guard a 12 6 0 0\n"));
    run(s, in.walk ? 6.0f : 3.0f, in);
    return state(s);
  };
  CHECK(approach({1, 0, false, true, false}) == Guard::kStasis);
  CHECK(approach({1, 0, false, false, false}) != Guard::kStasis);
  World shot(parse(room + "guard a 12 6 0 0\n"));
  shot.player.yaw = 3.1f;
  shot.fire();
  CHECK(state(shot) == Guard::kAlert);

  // A wall in between hides the player, and one that loses them comes looking.
  const std::string wall = "brush a 1 0 0 8.5 auto -1 0 0 -8 auto 0 1 0 12 auto 0 -1 0 -3 auto 0 0 1 5 auto 0 0 -1 0 auto\n";
  World hidden(parse(room + wall + "guard a 12 6 0 180\n"));
  run(hidden, 3, {});
  CHECK(state(hidden) == Guard::kStasis);
  World lost(parse(room + "guard a 12 6 0 180\n"));
  run(lost, 1, {});
  lost.player.eye = {4, 1, 1.7f};
  lost.map.brushes = parse(room + wall).brushes;
  run(lost, 1.2f, {});
  CHECK(state(lost) == Guard::kSeek);

  // Pain interrupts it, but cannot hold it still for good.
  World pain(parse(room + "guard a 12 6 0 180\n"));
  pain.guards[0].health = 1e6f;
  run(pain, 1, {});
  int stunned = 0;
  for (int i = 0; i < 300; ++i) {
    pain.hurtGuard(0, 1, {0, 0, 0});
    pain.step(1 / 60.f, {});
    stunned += state(pain) == Guard::kPain;
  }
  CHECK(stunned > 40 && stunned < 150);

  // Guards see, shoot and hit through portals, still and moving ones.
  World door(loadMap(maps + "/e3_97.p98map"));
  door.guards.push_back({});
  door.guards[0].sector = 1;
  door.guards[0].feet = {17, 4, 0};
  door.guards[0].yaw = 3.1415927f;
  place(door, "room_a", {7, 4, 0}, 0);
  run(door, 6, {});
  CHECK(door.lastHurtViaPortal && door.player.health < kPlayerHealth && door.guards[0].sector == 1);
  World rip(parse(room + "sector b blue 40 0 0 60 12 5\nrip p q a 8 6 0 0 2.4\nrip q p b 44 6 0 180 2.4\nguard b 50 6 0 180\n"));
  run(rip, 6, {});
  CHECK(rip.lastHurtViaPortal);
  // And the player shoots back the same way.
  World back(parse(room + "sector b blue 40 0 0 60 12 5\nrip p q a 8 6 0 0 2.4\nrip q p b 44 6 0 180 2.4\nguard b 50 6 0 0\n"));
  back.player.pitch = -0.04f;
  RayHit h = back.fire();
  CHECK(h.guard == 0 && h.portalsCrossed == 1 && state(back) == Guard::kPain);

  // On a balcony it minds the edge; on a stair it climbs.
  World high(parse(room + "brush a 1 0 0 14 auto -1 0 0 -10 auto 0 1 0 8 auto 0 -1 0 -4 auto 0 0 1 2.5 auto 0 0 -1 0 auto\nguard a 12 6 2.5 180\n"));
  bool fell = false;
  for (int i = 0; i < 60 * 20; ++i) {
    high.player.health = kPlayerHealth;
    high.step(1 / 60.f, {});
    fell |= high.guards[0].feet.z < 2.4f;
  }
  CHECK(!fell);
  World stair(parse(room + "brush a 1 0 0 20 auto -1 0 0 -8 auto 0 1 0 12 auto 0 -1 0 0 auto 0 0 1 0.4 auto 0 0 -1 0 auto\nguard a 6.5 9 0 0\n"));
  place(stair, "a", {16, 9, 0.4f}, 0);
  stair.guards[0].state = Guard::kAttack;
  for (int i = 0; i < 60 * 6; ++i) { stair.player.health = kPlayerHealth; stair.step(1 / 60.f, {}); }
  CHECK_NEAR(stair.guards[0].feet.z, 0.4, 5e-3);
}

static void testDestruction() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 4 6 1.7\n";
  auto nuke = [](World& w) {
    w.takeWeapon(Player::kBlaster);
    run(w, 1, {});
    w.launchNuke();
    run(w, 1.5f, {});
  };
  // Shots break a thing into pieces of its own, which come to rest on the floor and go away.
  World w(parse(room + "breakable a jar 8 5.8 0 8.4 6.2 1.8 crate 2 panel\n"));
  w.fire();
  CHECK(w.wallHealth[0] == 1 && w.chunks.empty() && w.decals.size() == 1 && w.decals[0].kind == Decal::kHole);
  w.fire();
  CHECK(w.wallHealth[0] == 0 && saw(w, "destroyed jar") && w.chunks.size() > 8 && w.chunks.size() <= 41);
  CHECK(w.decals.empty());  // the hole went with it
  run(w, 6, {});
  for (const Chunk& c : w.chunks) CHECK(c.resting && c.position.z > 0 && c.position.z < 0.1f && std::isfinite(c.turn.at(0, 0)));
  CHECK(w.trace(0, w.player.eye, {1, 0, 0}).wall == -1);
  run(w, 16, {});
  CHECK(w.chunks.empty());

  // The nuke breaks and kills what is near and in the open, and hurts its owner when close.
  const std::string yard = room + "breakable a near 13 7 0 13.5 7.5 1 crate 5 crate\nbreakable a far 19 0.5 0 19.5 1 1 crate 2 crate\nguard a 14 6 0 0\n"
                                  "box a 15.5 2 0 15.7 11 5 panel\nbreakable a behind 16.5 6 0 17 6.5 1 crate 1 crate\n";
  World n(parse(yard));
  nuke(n);
  CHECK(saw(n, "explosion") && saw(n, "destroyed near") && !saw(n, "destroyed far") && !saw(n, "destroyed behind"));
  CHECK(!n.guards[0].alive() && n.player.health > 60);
  CHECK(std::any_of(n.decals.begin(), n.decals.end(), [](const Decal& d) { return d.kind == Decal::kScorch; }));
  CHECK(n.player.battery < 0.3f);
  World close(parse(room));
  place(close, "a", {17.5f, 6, 0}, 0);
  nuke(close);
  CHECK(close.playerDead());
  // It also reaches through a doorway into the next room, and one tank sets off another.
  World chain(parse(room + "breakable a one 12 5 0 13 7 2 crate 1 crate blast 3\nbreakable a two 14 5 0 14.5 7 2 crate 2 crate blast 3\nbreakable a three 16.5 5 0 17 7 2 crate 1 crate\n"));
  chain.fire();
  run(chain, 0.5f, {});
  CHECK(saw(chain, "destroyed one") && saw(chain, "destroyed two") && saw(chain, "destroyed three"));
  World door(parse(room + "sector b blue 20 0 0 30 12 5\nportal p a b 20 6 1 0 1 0 0 0 1 0 2\nportal q b a 20 6 1 0 -1 0 0 0 1 0 2\nbreakable b pot 21 6 0 21.5 6.5 1 crate 1 crate\n"));
  door.explode(0, {19, 6, 1}, 5, 100);
  CHECK(saw(door, "destroyed pot"));

  // Blood lands on the wall behind whoever is hit, and every stain lies flat on its surface.
  World b(parse(room + "guard a 17.5 6 0 90\n"));
  b.player.pitch = -0.03f;
  CHECK(b.fire().guard == 0);
  int onWall = 0;
  for (const Decal& d : b.decals) {
    onWall += d.kind == Decal::kBlood && std::abs(d.center.x - 20) < 1e-3f;
    CHECK(d.rim.size() == 22);
    for (V3 p : d.rim) CHECK(std::abs(dot(p - d.center, d.normal)) < 1e-3f && p.y > 0 && p.y < 12 && p.z >= 0 && p.z < 5);
  }
  CHECK(onWall >= 1);
}

static void testHouseParts() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 4 6 1.7\n";
  CHECK_THROWS(parse(room + "box a 1 1 0 2 2 1 marble\n"), "unknown material");
  CHECK_THROWS(parse(room + "material x y.bmp 1 1 1 marble 1 1 1\n"), "unknown stand-in");
  CHECK_THROWS(parse(room + "box a 1 1 0 2 2 1 crate q+ crate\n"), "a side is one of");
  CHECK_THROWS(parse(room + "prop a lamp 3 3 0 0 vase\n"), "unknown breakable");
  CHECK_THROWS(parse(room + "exit a 1 1 0 2 2 2 ../x\n"), "without folder");
  CHECK_THROWS(parse(room + "door a d 8 5 0 8.1 6 2 8 5 up crate\n"), "left or right");
  Map m = parse(room + "material brick Brick.bmp 1 1 1.2 panel .6 .3 .2\nlook a brick floor none\nbox a 1 1 0 2 2 1 brick z+ crate\n");
  CHECK(m.sectors[0].wall == "brick" && m.brushes[0].materials.size() == 6);
  CHECK(std::count(m.brushes[0].materials.begin(), m.brushes[0].materials.end(), "crate") == 1);

  // A door in a wall: shut it stops you, opened it lets you through and stands at a right angle.
  const std::string wall = room + "box a 8 0 0 8.1 5.5 5 panel\nbox a 8 6.5 0 8.1 12 5 panel\ndoor a front 8 5.5 0 8.05 6.5 2.1 8 6.5 left crate\n";
  QuickWorld d(parse(wall));
  place(d, "a", {5, 6, 0}, 0);
  run(d, 2, {1, 0, false});
  CHECK(d.player.eye.x < 7.7f);
  d.use();
  CHECK(saw(d, "opened front"));
  run(d, 1, {});
  Box open = d.doorBox(0, true);
  CHECK(near(open.min, {8, 6.5f, 0}, 1e-3f) && near(open.max, {9, 6.55f, 2.1f}, 1e-3f));
  run(d, 1, {1, 0, false});
  CHECK(d.player.eye.x > 9);
  // It will not close on somebody standing in the doorway.
  place(d, "a", {8.05f, 6, 0}, 1.5707963f);
  d.doors[0].opening = false;
  run(d, 1, {});
  CHECK(d.doors[0].open > 0);
  place(d, "a", {12, 6, 0}, 0);
  run(d, 1, {});
  CHECK(d.doors[0].open == 0);

  World e(parse(room + "exit a 9 5 0 10 7 3 demo\n"));
  run(e, 1, {1, 0, false});
  CHECK(e.leaveFor.empty());
  run(e, 3, {1, 0, false});
  CHECK(e.leaveFor == "demo");
}

static void testCampaignParts() {
  const std::string room = "sector a green 0 0 0 20 12 5\nspawn a 4 6 1.7\n";
  // A beast runs up and bites; a wrench stops it, a crowbar sooner.
  World w(parse(room + "beast a 12 6 0 180\n"));
  run(w, 6, {});
  CHECK(saw(w, "beast alerted") && saw(w, "bitten") && w.player.health < kPlayerHealth && w.bolts.empty());
  auto blows = [&](bool crowbar) {
    World m(parse(room + "beast a 5.4 6 0 180\n"));
    m.player.crowbar = crowbar;
    m.takeWeapon(Player::kWrench);
    int n = 0;
    for (; n < 20 && m.guards[0].alive(); ++n) {
      m.player.health = kPlayerHealth;
      V3 to = m.guards[0].feet + V3{0, 0, .8f} - m.player.eye;
      m.player.yaw = std::atan2(to.y, to.x);
      m.player.pitch = std::asin(to.z / length(to));
      run(m, kSwingTime + 0.05f, {});
      m.pullTrigger();
    }
    CHECK(saw(m, "beast killed"));
    return n;
  };
  int wrench = blows(false), bar = blows(true);
  CHECK(bar < wrench && wrench <= 8);
  // Out of reach nothing happens.
  World far(parse(room + "beast a 9 6 0 0\n"));
  far.takeWeapon(Player::kWrench);
  run(far, 1, {});
  far.pullTrigger();
  CHECK(far.guards[0].health == kBeastHealth);

  // A small story: a locked door, its key, a switch that needs it, enemies that wait, a chain of events.
  const std::string story = room + "unarmed\ngroup pack waits\nbeast a 16 2 0 180 pack\nguard a 17 10 0 180 pack\n"
      "door a gate 8 5.5 0 8.05 6.5 2.1 8 6.5 left crate\nlock gate old_key\nitem a old_key thing 4 8 0.5 0 item_keys\n"
      "item a gun revolver 4 9.5 0.5 0 item_revolver\nswitch a lever 5.5 9 1 6 10 2 needs old_key\ntrigger corner a 0 0 0 2 2 3\nbreakable a pane 10 1 0 10.1 3 2 crate 3 crate\n"
      "on start text Find the key.\non lever bring pack\non lever after 1.5 later\non later break pane 1 0 0\non broken pane text It is open now.\non dead pack leave next_map\non corner blast a 18 1 1 2\n";
  CHECK_THROWS(parse(room + "on x open nothing\n"), "unknown door");
  CHECK_THROWS(parse(room + "on x dance\n"), "unknown action");
  CHECK_THROWS(parse(room + "beast a 9 6 0 0 pack\n"), "unknown group");
  World s(parse(story));
  run(s, 0.1f, {});
  CHECK(s.message == "Find the key." && s.player.weapon == Player::kWrench && !s.player.has[Player::kRevolver]);
  s.takeWeapon(Player::kRevolver);
  CHECK(s.player.weapon == Player::kWrench);
  CHECK(!s.guards[0].present && !s.trace(0, {4, 2, 0.8f}, {1, 0, 0}, 50, {true}).normal.y && s.trace(0, {4, 2, 0.8f}, {1, 0, 0}, 50, {true}).guard < 0);
  place(s, "a", {7, 6, 0}, 0);
  s.use();
  CHECK(!s.doors[0].opening && s.message == "Locked. You need the old key.");
  place(s, "a", {5, 9.5f, 0}, 0);
  s.use();
  CHECK(s.message == "You need the old key." && !s.switchUsed[0]);
  place(s, "a", {4, 8, 0}, 0);
  run(s, 0.1f, {});
  CHECK(s.carries("old_key") && s.itemTaken[0] && saw(s, "took old_key"));
  place(s, "a", {4, 9.5f, 0}, 0);
  run(s, 0.1f, {});
  CHECK(s.player.weapon == Player::kRevolver);

  // Saved here, and later loaded into a new world: everything is as it was.
  const std::string saved = s.save();
  place(s, "a", {5, 9.5f, 0}, 0);
  s.use();
  CHECK(s.guards[0].present && s.guards[1].present && s.guards[0].alive());
  run(s, 1.7f, {});
  CHECK(s.wallHealth[0] == 0 && s.message == "It is open now.");
  for (int i = 0; i < 2; ++i) s.hurtGuard(i, 1000, {});
  run(s, 0.1f, {});
  CHECK(s.leaveFor == "next_map");
  World again(parse(story));
  again.load(saved);
  CHECK(again.carries("old_key") && again.wallHealth[0] == 3 && !again.guards[0].present && again.player.has[Player::kRevolver] && again.time > 0.2f);
  CHECK(near(again.player.eye, {4, 9.5f, kEyeHeight}, 1e-2f) && again.save().size() == saved.size());
  place(again, "a", {7, 6, 0}, 0);
  again.use();
  CHECK(again.doors[0].opening);
  CHECK_THROWS(World(parse(room)).load(saved), "another version");
  CHECK_THROWS(again.load(saved.substr(0, saved.size() / 2)), "cut short");
  CHECK(again.doors[0].opening);  // a bad file changes nothing

  // What is carried comes along to the next level, and back after a death.
  World next(parse(room + "unarmed\n"));
  next.arrive(again.kit());
  next.hurtPlayer(1000, {}, false);
  next.restart();
  CHECK(next.carries("old_key") && next.player.has[Player::kRevolver] && !next.player.has[Player::kBlaster] && !next.playerDead());

  // A health station gives until it is empty; fire burns.
  World h(parse(room + "health a 6 6 1.5 -1 0 0\nfire a 10 6 0 1.2\n"));
  h.player.health = 20;
  place(h, "a", {5, 6, 0}, 0);
  for (int i = 0; i < 60 * 2; ++i) h.keepUsing(1 / 60.f);
  CHECK_NEAR(h.player.health, 20 + 2 * kStationRate, 0.5);
  for (int i = 0; i < 60 * 9; ++i) h.keepUsing(1 / 60.f);
  CHECK_NEAR(h.player.health, 20 + kStationCharge, 0.5);
  place(h, "a", {10, 6, 0}, 0);
  float before = h.player.health;
  run(h, 1.2f, {});
  CHECK(h.player.health < before);
}

// Plays a level by walking from place to place, as a player would.
struct Walk : World {
  explicit Walk(const char* name) : World(loadMap(maps + "/" + name + ".p98map")) {}
  void go(float seconds) {
    for (int i = 0; i < int(seconds * 60); ++i) {
      player.health = kPlayerHealth;  // this is about the way, not the fight
      step(1 / 60.f, {});
      if (inScene()) skipScene();
    }
  }
  // True once there, or once the level is left.
  bool to(float x, float y, bool jump = false) {
    for (int i = 0; i < 60 * 60 && leaveFor.empty(); ++i) {
      V3 d = V3{x, y, 0} - V3{player.eye.x, player.eye.y, 0};
      if (length(d) < 0.15f) return true;
      player.yaw = std::atan2(d.y, d.x);
      player.health = kPlayerHealth;
      step(1 / 60.f, {1, 0, jump});
      if (inScene()) skipScene();
    }
    if (leaveFor.empty()) std::cerr << "  stuck at " << player.eye.x << " " << player.eye.y << " on the way to " << x << " " << y << "\n";
    return !leaveFor.empty();
  }
  Person& who(const std::string& name) {
    for (size_t i = 0; i < people.size(); ++i)
      if (map.people[i].name == name) return people[i];
    throw std::runtime_error("nobody is called " + name);
  }
  // Straight ahead until the player is in that room.
  bool into(const char* room, float degrees) {
    face(degrees);
    for (int i = 0; i < 60 * 8; ++i) {
      if (map.sectors[size_t(player.sector)].name == room) return true;
      player.health = kPlayerHealth;
      step(1 / 60.f, {1, 0, false});
    }
    std::cerr << "  no way into " << room << " from " << player.eye.x << " " << player.eye.y << "\n";
    return false;
  }
  void face(float degrees, float pitch = 0) {
    player.yaw = degrees * 0.0174533f;
    player.pitch = pitch;
  }
  bool open(float degrees, const char* name) {
    face(degrees);
    use();
    go(1);
    return saw(*this, std::string("opened ") + name);
  }
  int alive() const { return int(std::count_if(guards.begin(), guards.end(), [](const Guard& g) { return g.alive(); })); }
  void killAll() {
    for (size_t i = 0; i < guards.size(); ++i)
      if (guards[i].alive()) hurtGuard(int(i), 1000, player.eye);
    go(1);
  }
};

static void testHouse() {
  Walk w("talon_house");
  CHECK(w.map.guards.size() == 5 && w.map.doors.size() == 7 && w.map.props.size() > 15 && w.alive() == 0);
  for (const Prop& p : w.map.props) CHECK(p.wall >= 0 || p.model == "bathtub");  // all but the tub can be broken
  // Nothing in his hands at home, and no way out like that; then the wrench from the table.
  CHECK(!w.player.has[Player::kRevolver] && !w.player.has[Player::kWrench] && w.player.weapon == Player::kNothing && !w.player.mines);
  // The light takes the elders while he looks on from the garage. Then he comes to at home.
  w.go(.2f);
  CHECK(w.inScene() || w.dark() > 0 || w.player.feet().x > 30);
  w.go(8);
  CHECK(w.who("elder").state == Person::kGone && w.who("elder3").state == Person::kGone && w.who("old_man").state == Person::kStands && w.dark() == 0 && !w.inScene());
  CHECK(w.player.feet().x < 20 && w.player.feet().y > 12);
  w.throwMine();
  w.pullTrigger();
  CHECK(w.mines.empty() && w.doors[0].locked && w.doors[6].locked);
  w.happen("tried front_door");
  CHECK(w.message.find("empty-handed") != std::string::npos);
  CHECK(w.player.grounded && std::abs(w.player.feet().z - 0.2f) < 0.01f && saw(w, "explosion"));
  // Through every door of the house.
  CHECK(w.to(18.67f, 19.2f) && w.open(90, "hall_door") && w.to(18.67f, 20.85f) && w.to(15.07f, 20.75f) && w.open(90, "bathroom_door"));
  CHECK(w.to(15.07f, 23.5f) && w.to(15.07f, 20.85f) && w.to(19.47f, 20.75f) && w.open(90, "bedroom_door"));
  CHECK(w.to(19.47f, 23.3f) && w.to(17.7f, 23.7f) && w.carries("revolver") && w.player.weapon == Player::kRevolver);
  CHECK(w.to(19.47f, 23.3f) && w.to(19.47f, 20.85f) && w.to(25.47f, 20.75f) && w.open(90, "store_door"));
  CHECK(w.to(25.47f, 23.3f) && w.to(25.47f, 20.85f) && w.to(25.67f, 20.95f) && w.open(-90, "kitchen_door"));
  CHECK(w.to(25.67f, 18.5f) && w.to(24.9f, 14.6f) && w.to(21, 14.6f) && w.to(21, 16) && w.to(18.9f, 16) && w.to(18.07f, 13) && w.open(-90, "front_door"));
  // The porch brings the first beasts, and they find the player.
  CHECK(w.to(18.07f, 9));
  CHECK(w.alive() == 2 && w.player.feet().z < 0.1f);
  w.go(9);
  CHECK(saw(w, "bitten"));
  CHECK(w.who("old_man").state == Person::kFallen && w.who("mary").state == Person::kWaits);
  // Mary runs out and is taken, in full view of the camera, where nothing can happen to the player.
  for (size_t i = 0; i < w.guards.size(); ++i)
    if (w.guards[i].alive()) w.hurtGuard(int(i), 1000, w.player.eye);
  std::string saved;
  bool ran = false;
  for (int i = 0; i < 60 * 12 && w.who("mary").state != Person::kTaken; ++i) {
    w.step(1 / 60.f, {1, 0, false});
    if (w.who("mary").state == Person::kRuns) {
      ran = true;
      const V3 stood = w.player.eye;
      const float health = w.player.health;
      w.step(1 / 60.f, {1, 0, false});
      w.hurtPlayer(50, {}, false);
      CHECK(w.inScene() && length(w.player.eye - stood) < .05f && w.player.health == health);
    }
  }
  CHECK(ran && w.who("mary").state == Person::kTaken);
  saved = w.save();
  w.go(9);
  CHECK(w.who("mary").state == Person::kGone && w.message.find("bus") != std::string::npos);
  World again(w.map);
  again.load(saved);
  CHECK(again.people.size() == w.people.size() && std::any_of(again.people.begin(), again.people.end(), [](const Person& p) { return p.state == Person::kTaken; }) && again.save() == saved);
  // The bus needs its keys, which are down in the pit; one can climb out again.
  CHECK(w.to(31, 9.5f) && w.to(38.5f, 11.07f) && w.to(42, 11.07f) && w.to(43.3f, 12.65f) && w.to(43.8f, 14.6f) && w.carries("crowbar") && w.player.crowbar);
  CHECK(w.to(43.3f, 12.65f) && w.to(48.9f, 12.75f) && w.player.feet().z < -1.5f && w.carries("bus_keys") && w.alive() == 2);
  CHECK(w.to(43.0f, 12.65f) && w.player.feet().z > -0.01f);
  w.killAll();
  CHECK(w.to(43.0f, 14.2f) && w.to(52.5f, 16.2f));
  w.face(90, -0.2f);
  w.use();
  CHECK(saw(w, "used bus"));
  w.go(5);
  CHECK(saw(w, "destroyed garage_wall11") && w.leaveFor == "gas_station");
}

static void testGasStation() {
  Walk w("gas_station");
  w.player.has[Player::kRevolver] = true;
  CHECK(w.map.guards.size() == 10 && w.alive() == 0 && w.map.corpses.size() == 1);
  CHECK(w.to(27, 24.5f) && w.alive() == 3);
  w.go(8);
  CHECK(saw(w, "bitten"));
  w.killAll();
  // The front door is locked, so through the workshop.
  CHECK(w.to(28.5f, 34.4f));
  w.face(90);
  w.use();
  CHECK(w.message == "It is locked." && w.to(30, 32.5f) && w.to(43.5f, 32.5f) && w.to(43.5f, 37.0f) && w.to(39.6f, 38.6f) && w.to(39.2f, 41.87f) && w.open(180, "work_door"));
  CHECK(w.to(36.7f, 41.8f) && w.to(36.4f, 40.0f) && w.to(30, 39.9f) && w.to(28.7f, 41.8f) && w.to(26.8f, 41.7f) && w.to(26.8f, 39.4f) && w.carries("truck_keys"));
  w.go(3);
  CHECK(w.alive() == 2 && saw(w, "destroyed shop_glass0") && w.doors[0].open > 0.9f);
  w.go(8);
  w.killAll();
  CHECK(w.to(26.8f, 41.7f) && w.to(28.6f, 41.8f) && w.to(28.6f, 34) && w.to(50.5f, 32.8f) && w.to(55, 32.5f));
  // The machine-man puts down one of its own, blows up the tanks, and turns to him.
  w.go(2);
  CHECK(w.who("hurt_beast").state == Person::kFallen && w.who("machine_man").state == Person::kGone && w.alive() == 5 && !w.carries("half_a_gun"));
  w.go(8);
  w.killAll();
  CHECK(w.carries("half_a_gun"));
  // The trailers can be entered.
  CHECK(w.to(55.5f, 25.5f) && w.to(61.97f, 25.5f) && w.to(61.97f, 28.5f) && w.player.feet().z > 0.55f && w.to(61.97f, 25.5f) && w.to(65.6f, 25.8f) && w.to(65.6f, 28.9f));
  w.face(90, -0.2f);
  w.use();
  w.go(1);
  CHECK(w.leaveFor.empty());  // not before he has said where to
  w.go(8);
  CHECK(w.leaveFor == "missile_base");
}

// Every level leads to the next one of the chapter, and to no other.
static void testOrder() {
  const char* order[] = {"talon_house", "gas_station", "missile_base", "canyon", "trocaran_shuttle"};
  for (int i = 0; i < 5; ++i) {
    Map m = loadMap(maps + "/" + order[i] + ".p98map");
    std::vector<std::string> next;
    for (const Exit& e : m.exits) next.push_back(e.map);
    for (const Script& e : m.scripts)
      if (e.action == "leave") next.push_back(e.a);
    CHECK(next.empty() == (i == 4));
    for (const std::string& to : next) CHECK(i < 4 && to == order[i + 1]);
  }
}

// Backing out of a room does not end a fight: enemies come through ordinary doorways.
static void testPursuit() {
  Walk w("missile_base");
  CHECK(w.to(22, 11.8f) && w.to(27, 16) && w.to(27, 22));
  w.killAll();
  CHECK(w.to(28, 30) && w.into("stairs", 90) && w.to(101.5f, 12.5f) && w.into("control", 90) && w.to(205.2f, 9.6f));
  w.happen("surprise");
  w.go(0.1f);
  CHECK(w.to(203, 1) && w.into("stairs", -90) && w.to(101.5f, 9.5f));
  int beast = -1;
  for (size_t i = 0; i < w.guards.size(); ++i)
    if (w.guards[i].alive() && w.map.groups[size_t(w.guards[i].group)].name == "control_pack") beast = int(i);
  CHECK(beast >= 0);
  if (beast < 0) return;
  w.events.clear();
  w.go(8);
  const Guard& g = w.guards[size_t(beast)];
  CHECK(w.map.sectors[size_t(g.sector)].name == "stairs" && saw(w, "bitten"));
  const Box& room = w.map.sectors[size_t(g.sector)].box;
  CHECK(g.feet.x > room.min.x && g.feet.x < room.max.x && g.feet.y > room.min.y && g.feet.y < room.max.y && g.grounded);
}

static void testShuttle() {
  // Gas takes the breath until a port is broken, which also lets go of the shutter.
  World w(loadMap(maps + "/trocaran_shuttle.p98map"));
  place(w, "lock", {404.8f, 3.4f, 0}, 90);
  auto wait = [&](float seconds) { for (int i = 0; i < int(seconds * 60); ++i) w.step(1 / 60.f, {}); };
  auto shutter = [&] { for (size_t i = 0; i < w.doors.size(); ++i) if (w.map.doors[i].name == "shield") return w.doors[i].open; return -1.0f; };
  wait(4);
  CHECK(w.player.health == kPlayerHealth && shutter() == 0);  // time to look around
  wait(6);
  CHECK(w.player.health < 95 && w.player.health > 30);
  const std::string inGas = w.save();
  // The energy gun cannot break the port. The Colt can.
  auto port = [&] { for (size_t i = 0; i < w.map.walls.size(); ++i) if (w.map.walls[i].name == "port0") return w.wallHealth[i]; return -1; };
  auto aim = [&](Player::Weapon with) { w.takeWeapon(with); wait(.6f); V3 d = V3{404.1f, 6.86f, 1.75f} - w.player.eye; w.player.yaw = std::atan2(d.y, d.x); w.player.pitch = std::atan2(d.z, std::hypot(d.x, d.y)); };
  aim(Player::kBlaster);
  for (int i = 0; i < 6; ++i) { w.pullTrigger(); wait(.3f); }
  CHECK(port() == 2 && w.message.find("Colt") != std::string::npos);
  aim(Player::kRevolver);
  for (int i = 0; i < 2; ++i) { w.pullTrigger(); wait(.6f); }
  CHECK(port() == 0);
  wait(3);
  const float left = w.player.health;
  CHECK(shutter() == 1);
  wait(5);
  CHECK(w.player.health == left);
  World again(w.map);
  again.load(inGas);
  CHECK(again.save() == inGas && again.gas[size_t(again.player.sector)].flow == 1);
  // On the bridge he is beaten, not killed.
  w.happen("swarm_in");
  w.hurtPlayer(500, {}, false);
  CHECK(!w.playerDead() && w.dark() == 0);
  // Black, then the lamp, the grey ones and the blade; black again, then what lies on the next table.
  float darkest = 0, lightest = 1;
  for (int i = 0; i < 40; ++i) {
    wait(1);
    if (w.dark() == 1) darkest = 1;
    else if (darkest == 1 && w.inScene()) lightest = std::min(lightest, w.dark());
  }
  CHECK(darkest == 1 && lightest == 0 && w.dark() == 1 && w.message.find("Chapter 2") != std::string::npos);
  w.hurtPlayer(500, {}, false);
  CHECK(!w.playerDead());
}

static void testMissileBase() {
  Walk w("missile_base");
  w.player.has[Player::kRevolver] = true;
  CHECK(w.map.sectors.size() == 8 && w.map.guards.size() == 12);
  CHECK(w.to(22, 11.8f) && w.to(27, 16) && w.to(27, 22) && saw(w, "beast alerted"));
  w.go(8);
  CHECK(saw(w, "bitten"));
  w.killAll();
  CHECK(w.to(28, 30) && w.into("stairs", 90));
  CHECK(w.to(101.5f, 12.5f) && w.player.feet().z < -4.3f && w.into("control", 90));
  // The silo stays shut until the power is on.
  CHECK(w.to(203, 9.6f));
  w.face(90);
  w.use();
  CHECK(w.message == "It is locked." && w.to(205.2f, 9.6f));
  w.face(90, -0.3f);
  w.use();
  w.go(3);
  CHECK(saw(w, "used power") && w.doors[0].open > 0.9f && saw(w, "beast alerted"));
  w.killAll();
  CHECK(w.to(203, 9.4f) && w.into("silo", 90) && w.player.feet().z > 11.9f);
  w.go(1);
  // All the way down along the walls.
  CHECK(w.to(313.5f, 1.2f) && w.to(316.0f, 2.8f) && w.to(318.8f, 4.0f) && w.to(318.8f, 15.5f));
  CHECK(std::abs(w.player.feet().z - 8) < 0.05f);
  w.killAll();
  CHECK(w.to(317.0f, 16.6f) && w.to(314.4f, 18.2f) && w.to(304.4f, 18.4f) && w.to(302.8f, 16.8f) && std::abs(w.player.feet().z - 4) < 0.05f);
  CHECK(w.to(301.4f, 15.2f) && w.to(301.3f, 10.0f) && w.to(301.3f, 5.4f) && w.player.feet().z < 0.5f && w.to(303.2f, 5.2f) && w.player.feet().z < 0.05f);
  CHECK(w.to(304.5f, 10) && w.to(307.5f, 15.5f) && w.into("tunnel", 90));
  // The wall does not give way to one shot, but to the drums in front of it.
  CHECK(w.to(402, 17.5f));
  w.go(1);
  w.takeWeapon(Player::kRevolver);
  w.go(1);
  w.face(90, -0.2f);
  for (int i = 0; i < 6; ++i) { w.pullTrigger(); w.go(0.6f); }
  CHECK(saw(w, "explosion") && saw(w, "destroyed weak10") && saw(w, "destroyed weak20"));
  CHECK(w.to(402, 22.0f) && w.into("old_alien", 90));
  w.go(1);
  w.killAll();
  CHECK(w.to(505.5f, 6.2f) && w.to(508.2f, 8.4f) && w.to(509.2f, 8.9f) && w.player.has[Player::kBlaster]);
  w.go(4);
  CHECK(w.doors[1].open > 0.9f);
  w.killAll();
  CHECK(w.to(509.0f, 7.4f) && w.to(512.5f, 8) && w.to(517.2f, 9) && w.into("new_alien", 0) && w.to(609, 4) && w.alive() == 3);
  w.killAll();
  CHECK(w.to(626, 4) && w.into("way_out", 0) && w.to(709.5f, 2.5f) && w.leaveFor == "canyon");

  Walk c("canyon");
  // First the beasts, then the crew comes down the ramp.
  CHECK(c.to(23.2f, 15) && c.alive() == 2);
  c.go(6);
  c.killAll();
  c.go(3);
  CHECK(c.alive() == 2);
  CHECK(c.to(24.0f, 21) && c.to(23, 31.5f) && c.to(23, 36));
  c.killAll();
  CHECK(c.to(23, 40.5f) && c.player.feet().z > 2.3f && c.to(23, 43));
  c.go(1);
  CHECK(c.leaveFor == "trocaran_shuttle" && std::any_of(c.events.begin(), c.events.end(), [](const std::string& e) { return e.find("Chapter 1") != std::string::npos; }));
}

// What is said, and when nobody would want to hear it.
static void testLines() {
  auto world = [](const std::string& text) {
    std::istringstream in("version 1\nsector room slate 0 0 0 10 10 3\nspawn room 2 2 1.7 0\n" + text);
    return World(parseMap(in, "t"));
  };
  auto wait = [](World& w, float s) { for (int i = 0; i < int(s * 60); ++i) w.step(1 / 60.f, {}); };
  World w = world("person room mary 5 5 0 0 mary\non one speak a talon Words.\non one after 1 two\non two unless one speak b talon Never.\non joke aside c talon Ha.\n"
                  "on film camera room 2 8 8 2 at mary\non film after 1.8 more\non more camera room 2 8 8 2 5 5 1\non film glide mary 8 5 0 1\n");
  wait(w, 1);
  w.happen("one");
  CHECK(w.message == "Words." && w.spoken.size() == 1 && w.spoken[0].line == "a" && w.tellsStory());
  w.happen("joke");  // somebody is talking
  CHECK(w.spoken.size() == 1);
  wait(w, 6);
  CHECK(w.spoken.size() == 1);  // "two" came after "one"
  w.happen("joke");
  CHECK(w.spoken.size() == 2 && w.message == "Ha.");
  // A scene can be skipped, all of it, and leaves everything as if it had been watched.
  w.happen("film");
  CHECK(w.inScene());
  w.skipScene();
  CHECK(!w.inScene() && length(w.people[0].feet - V3{8, 5, 0}) < .01f);
  // Doing nothing gets a remark, but not all the time.
  w.cues.clear();
  wait(w, 30);
  CHECK(w.cues.empty());
  wait(w, 30);
  CHECK(w.cues.size() == 1 && w.cues[0] == Cue::kIdle);
  // However long a voice takes, the scene waits for it, and so does the next line. Not a shout.
  auto cut = [&](float lasts) {
    World v = world("on go camera room 3 8 8 2 5 5 1\non go speak a talon One two.\non go after 2.8 next\non next camera room 3 8 2 2 5 5 1\non next speak b talon Three.\non next after 2 end\non end leave far\n");
    v.happen("go");
    v.talkingUntil = v.time + lasts;
    const float from = v.time;
    for (int i = 0; i < 1200 && v.spoken.size() < 2; ++i) { v.step(1 / 60.f, {}); CHECK(v.inScene()); }
    return v.time - from;
  };
  CHECK(std::abs(cut(1) - 2.8f) < .05f && std::abs(cut(6) - 6) < .05f);
  World q = world("on one speak a talon First.\non two speak b talon Second.\non three speak c talon Third!\n");
  q.happen("one");
  q.talkingUntil = q.time + 3;
  q.happen("two");
  q.happen("two");
  CHECK(q.spoken.size() == 1);
  const std::string between = q.save();
  wait(q, 2.9f);
  CHECK(q.spoken.size() == 1);
  wait(q, .3f);
  CHECK(q.spoken.size() == 2 && q.message == "Second.");
  q.happen("three");
  CHECK(q.spoken.size() == 3);
  World r = q;
  r.load(between);
  wait(r, 5);
  CHECK(r.message == "Second.");
  // Each line is said by one person, in the same words everywhere.
  std::map<std::string, std::string> all;
  for (const char* level : {"talon_house", "gas_station", "missile_base", "canyon", "trocaran_shuttle"})
    for (const Script& s : loadMap(maps + "/" + level + ".p98map").scripts)
      if (s.action == "speak" || s.action == "aside") CHECK(all.emplace(s.a, s.who + s.b).first->second == s.who + s.b);
  CHECK(all.size() > 60);
  // The house has things to try.
  Walk h("talon_house");
  h.go(3);
  h.player.eye = {14.2f, 23.2f, 1.75f};
  h.messageAt = h.talkingUntil = -100;
  h.face(180, -.6f);
  h.use();
  CHECK(h.spoken.size() > 0 && h.spoken.back().line == "house_toilet");
}

static void testInteraction() {
  QuickWorld w(loadMap(maps + "/ch01_earth_opening.p98map"));
  // Shoot the holding-chamber bulkhead from the opening room, through the portal.
  place(w, "talon_opening", {12.8f, 6, 0}, 0);
  RayHit h = w.fire();
  CHECK(h.wall == 0 && h.portalsCrossed == 1);
  CHECK_NEAR(h.distance, 1.2 + 5, 1e-3);
  run(w, 4, {1, 0, false});
  CHECK_NEAR(w.player.feet().x, 23 - kPlayerRadius, 1e-3);  // bulkhead blocks
  CHECK(saw(w, "trigger first_alien_holding") && !saw(w, "trigger abduction"));
  w.fire(); w.fire();
  CHECK(saw(w, "destroyed bulkhead"));
  CHECK(w.trace(w.player.sector, w.player.eye, {1, 0, 0}).wall == -1);
  run(w, 3, {1, 0, false});
  CHECK(w.player.feet().x > 28);
}

int main() {
  testMaps();
  testMovement();
  testPortals();
  testGravity();
  testBrushes();
  testDocumentedMovement();
  testRips();
  testMines();
  testShooting();
  testDestruction();
  testHouseParts();
  testGuards();
  testCampaignParts();
  testHouse();
  testGasStation();
  testOrder();
  testLines();
  testPursuit();
  testShuttle();
  testMissileBase();
  testInteraction();
  {  // The energy gun: slow pulses that push, hurt through portals, and drain a battery.
    std::istringstream in("version 1\nsector a slate 0 0 0 20 6 4\nspawn a 2 3 1.7 0\nguard a 9 3 0 0\n");
    World w(parseMap(in, "test"));
    CHECK(w.cues.size() == 1 && w.cues[0] == Cue::kStart);
    for (int i = 0; i < 30; ++i) w.step(1 / 60.f, {});
    w.takeWeapon(Player::kBlaster);
    w.pullTrigger();
    CHECK(w.bolts.empty());  // not while it is being drawn
    for (int i = 0; i < 30; ++i) w.step(1 / 60.f, {});
    w.player.pitch = -0.05f;
    w.pullTrigger();
    CHECK(w.bolts.size() == 1 && w.bolts[0].owner == -1 && w.player.battery < 1);
    CHECK(w.guards[0].health == kGuardHealth);  // it has not arrived yet
    for (int i = 0; i < 30; ++i) w.step(1 / 60.f, {});
    CHECK(w.guards[0].health < kGuardHealth);
    for (int i = 0; i < 600 && w.guards[0].alive(); ++i) {
      V3 to = normalize(w.guards[0].feet + V3{0, 0, 1.1f} - w.player.eye);
      w.player.yaw = std::atan2(to.y, to.x);
      w.player.pitch = std::asin(to.z);
      w.pullTrigger();
      w.step(1 / 60.f, {});
    }
    CHECK(!w.guards[0].alive() && w.cues.back() == Cue::kClear);
    w.player.battery = 0;
    size_t flying = w.bolts.size();
    w.pullTrigger();
    CHECK(w.bolts.size() == flying);
    for (int i = 0; i < 60 * 16; ++i) w.step(1 / 60.f, {});
    CHECK(w.player.battery == 1);
    // An empty revolver is still empty after a change, and is loaded then.
    w.takeWeapon(Player::kRevolver);
    w.player.rounds = 0;
    w.takeWeapon(Player::kBlaster);
    for (int i = 0; i < 300; ++i) w.step(1 / 60.f, {});
    CHECK(w.player.rounds == 0 && !w.reloading());
    w.takeWeapon(Player::kRevolver);
    CHECK(w.reloading());
    for (int i = 0; i < 120; ++i) w.step(1 / 60.f, {});
    CHECK(w.player.rounds == kCylinder);
  }
  return finish("world");
}
