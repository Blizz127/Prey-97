#include <algorithm>
#include <sstream>

#include "../engine/core/world.hpp"
#include "check.hpp"
using namespace prey;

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
  w.player.feet = feet;
  w.player.velocity = {};
  w.player.yaw = yaw;
}
static bool insideRoom(const World& w) {
  const Box& b = w.map.sectors[w.player.sector].box;
  V3 f = w.player.feet;
  return f.x >= b.min.x && f.x <= b.max.x && f.y >= b.min.y && f.y <= b.max.y &&
         f.z >= b.min.z && f.z + kPlayerHeight <= b.max.z + 1e-3f;
}

static void testMaps() {
  for (const char* n : {"/e3_97.p98map", "/ch01_earth_opening.p98map", "/portal_lab.p98map"}) {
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
  CHECK_THROWS(parse(room + "portal p a b 9 5 1 0 1 0 0 0 1 0 2\n"), "must lie on the wall");
  CHECK_THROWS(parse(room + "portal p a b 10 5 1 0 -1 0 0 0 1 0 2\n"), "must lie on the wall");
  CHECK_THROWS(parse(room + "portal p a b 10 9.5 1 0 1 0 0 0 1 0 2\n"), "extends past");
  CHECK_THROWS(parse(room + "portal p a b 5 5 0 1 0 0 0 1 0 0 2\n"), "wall portals only");
  CHECK_THROWS(loadMap("/nonexistent"), "cannot open");
}

static void testMovement() {
  World w(loadMap(maps + "/e3_97.p98map"));
  V3 start = w.player.feet;
  run(w, 2, {});
  CHECK(length(w.player.feet - start) < 1e-3f);  // idle means idle

  // Facing +x, strafing right is -y; moving the mouse right turns right.
  run(w, 0.2f, {0, 1, false});
  CHECK(w.player.feet.y < start.y - 0.1f);
  float yaw = w.player.yaw;
  w.look(100, 0);
  CHECK(w.player.yaw < yaw);

  // Walls stop the body, and motion along the wall continues.
  place(w, "room_a", {5, 8, 0}, 0.785398f);
  run(w, 1.5f, {1, 0, false});
  CHECK_NEAR(w.player.feet.y, 10 - kPlayerRadius, 1e-3);
  CHECK(w.player.feet.x > 7);

  place(w, "room_a", {5, 5, 0}, 0);
  w.step(1 / 60.f, {});
  float peak = 0;
  for (int i = 0; i < 90; ++i) { w.step(1 / 60.f, {0, 0, i == 0}); peak = std::max(peak, w.player.feet.z); }
  CHECK(peak > 0.6f && peak < 0.9f);
  CHECK_NEAR(w.player.feet.z, 0, 1e-3);
}

static void testPortals() {
  World w(loadMap(maps + "/e3_97.p98map"));
  place(w, "room_a", {8, 4.3f, 0}, 0);
  run(w, 2, {1, 0, false});
  CHECK(w.portalCrossings == 1 && saw(w, "portal a"));
  CHECK(w.map.sectors[w.player.sector].name == "room_b");
  CHECK_NEAR(w.player.feet.y, 4.3, 1e-3);
  run(w, 3, {-1, 0, false});  // and back out the way we came
  CHECK(w.portalCrossings == 2 && w.map.sectors[w.player.sector].name == "room_a");

  // Beside the aperture the wall is solid.
  place(w, "room_a", {8, 7, 0}, 0);
  run(w, 2, {1, 0, false});
  CHECK(w.portalCrossings == 2);
  CHECK_NEAR(w.player.feet.x, 10 - kPlayerRadius, 1e-3);

  // While standing in the doorway the jambs block sideways motion.
  place(w, "room_a", {9.95f, 4, 0}, 0);
  run(w, 1, {0, 1, false});
  CHECK_NEAR(w.player.feet.y, 3 + kPlayerRadius, 1e-3);
  CHECK_NEAR(w.player.feet.x, 9.95, 1e-3);

  // A right-angle portal turns position, view and velocity together.
  World lab(loadMap(maps + "/portal_lab.p98map"));
  place(lab, "hall", {6, 4, 0}, 1.5707963f);
  run(lab, 1, {1, 0, false});
  CHECK(lab.map.sectors[lab.player.sector].name == "vault");
  CHECK_NEAR(lab.player.yaw, 0, 1e-4);
  CHECK_NEAR(lab.player.feet.y, 4, 1e-2);
  CHECK(lab.player.velocity.x > 3.5f);

  // Self-linked hall: walking straight loops forever.
  place(lab, "hall", {6, 3, 0}, 0);
  int before = lab.portalCrossings;
  run(lab, 12, {1, 0, false});
  CHECK(lab.portalCrossings - before == 4);

  // Random walks through every map never leave the rooms.
  unsigned seed = 1;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 16) / 65535.f; };
  for (const char* n : {"/e3_97.p98map", "/ch01_earth_opening.p98map", "/portal_lab.p98map"}) {
    World r(loadMap(maps + n));
    bool ok = true;
    Input in;
    for (int i = 0; i < 60000 && ok; ++i) {
      if (i % 20 == 0) in = {rnd() * 2 - 0.6f, rnd() * 2 - 1, rnd() < 0.2f};
      r.look((rnd() - 0.5f) * 120, 0);
      r.step(rnd() * 0.05f, in);
      ok = insideRoom(r);
    }
    CHECK(ok);
    CHECK(r.portalCrossings > 0);
  }
}

static void testInteraction() {
  World w(loadMap(maps + "/ch01_earth_opening.p98map"));
  // Shoot the holding-chamber bulkhead from the opening room, through the portal.
  place(w, "talon_opening", {12.8f, 6, 0}, 0);
  RayHit h = w.fire();
  CHECK(h.wall == 0 && h.portalsCrossed == 1);
  CHECK_NEAR(h.distance, 1.2 + 5, 1e-3);
  run(w, 4, {1, 0, false});
  CHECK_NEAR(w.player.feet.x, 23 - kPlayerRadius, 1e-3);  // bulkhead blocks
  CHECK(saw(w, "trigger first_alien_holding") && !saw(w, "trigger abduction"));
  w.fire(); w.fire();
  CHECK(saw(w, "destroyed bulkhead"));
  CHECK(w.trace(w.player.sector, w.player.eye(), {1, 0, 0}).wall == -1);
  run(w, 3, {1, 0, false});
  CHECK(w.player.feet.x > 28);
}

int main() {
  testMaps();
  testMovement();
  testPortals();
  testInteraction();
  return finish("world");
}
