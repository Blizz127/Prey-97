#include <cmath>
#include <sstream>

#include "../engine/input/pad.hpp"
#include "check.hpp"
using namespace prey;

static const std::string maps = PREY_MAP_DIR;
static constexpr float kFrame = 1 / 60.f;

// Somebody stands `far` metres ahead, `side` radians to the right of the middle of the view.
static World facing(float far, float side) {
  World w(loadMap(maps + "/combat_lab.p98map"));
  w.player.sector = w.map.findSector("foundry");
  w.player.frame = {};
  Guard& g = w.guards.at(1);
  CHECK(g.sector == w.player.sector);
  w.guards.at(2).health = 0;
  w.player.pitch = 0;
  w.player.yaw = 0;
  for (int i = 0; i < 360; ++i) {  // from wherever there is nothing in between
    w.player.yaw = float(i) * 0.0174533f;
    w.player.eye = g.feet + V3{0, 0, 1.25f} - w.player.forward() * far;
    const Box& room = w.map.sectors[size_t(w.player.sector)].box;
    bool inside = true;
    for (int k = 0; k < 3; ++k) inside = inside && w.player.eye[k] > room.min[k] && w.player.eye[k] < room.max[k];
    if (inside && w.clearLine(w.player.sector, w.player.eye, g.feet + V3{0, 0, 1.25f})) break;
  }
  w.turn(side, 0);
  return w;
}

int main() {
  // --- sticks
  CHECK(deadzone({0.1f, 0.08f}, 0.14f).x == 0);
  CHECK(std::abs(deadzone({1, 0}, 0.14f).x - 1) < 1e-5f);
  const Stick corner = deadzone({0.9f, 0.9f}, 0.14f);
  CHECK(std::hypot(corner.x, corner.y) < 1.0001f);
  const Stick little = deadzone({0.16f, 0}, 0.14f);  // begins gently, without a jump
  CHECK(little.x > 0 && little.x < 0.05f);

  // --- settings survive, and nonsense in the file does no harm
  Controls c;
  c.look = 8, c.mouse = 3, c.invert = true, c.assist = 0, c.rumble = false;
  std::stringstream file;
  writeControls(file, c);
  file << "look 99x\nnothing 4\n\xff\xfe\n";
  const Controls back = readControls(file);
  CHECK(back.look == 10 && back.mouse == 3 && back.invert && back.assist == 0 && !back.rumble);
  CHECK(Controls{}.mouseScale() == 1.0f);

  // --- looking
  Controls plain;
  plain.assist = 0;
  auto turned = [&](Stick right, float seconds, const Controls& with, float aim = 0) {
    World w = facing(6, 1.5f);  // nobody near the middle
    w.player.yaw = 0;
    w.player.aim = aim;
    PadLook look;
    float yaw = 0, pitch = w.player.pitch, before = w.player.yaw;
    for (int i = 0; i < int(seconds * 60); ++i) {
      look.update(w, {{}, right, aim, 0}, with, kFrame);
      yaw += std::remainder(w.player.yaw - before, 6.2831853f);
      before = w.player.yaw;
    }
    return V3{yaw, w.player.pitch - pitch, 0};
  };
  const float full = turned({1, 0}, 1, plain).x, half = turned({0.5f, 0}, 1, plain).x;
  CHECK(full < -2.4f && full > -5);        // right is right, half a turn and more in a second
  CHECK(half < 0 && half > full * 0.25f);  // and half way is for aiming
  CHECK(turned({0, -1}, 0.3f, plain).y > 0.2f);
  Controls upside = plain;
  upside.invert = true;
  CHECK(turned({0, -1}, 0.3f, upside).y < -0.2f);
  CHECK(turned({1, 0}, 1, plain, 1).x > full * 0.5f);  // slower along the gun
  Controls quick = plain;
  quick.look = 10;
  CHECK(turned({1, 0}, 1, quick).x < full * 1.4f);
  CHECK(turned({0.05f, 0.05f}, 2, plain).x == 0);  // a worn stick does not drift

  // --- help with aiming
  {
    World w = facing(6, 0.05f);
    const PadLook::Mark m = PadLook::nearest(w);
    CHECK(m.found && m.guard == 1);
    CHECK(std::abs(m.yaw - 0.05f) < 0.01f);  // turned left, so that he is on the right
    PadLook look;
    for (int i = 0; i < 12; ++i) look.update(w, {{}, {}, 1, 0}, Controls{}, kFrame);
    CHECK(PadLook::nearest(w).off < 0.035f);  // raising the gun finds him
    const float now = w.player.yaw;
    for (int i = 0; i < 60; ++i) look.update(w, {{}, {}, 1, 0}, Controls{}, kFrame);
    CHECK(std::abs(w.player.yaw - now) < 0.02f);  // once
  }
  {
    World w = facing(6, 0.05f);
    PadLook look;
    const float yaw = w.player.yaw;
    for (int i = 0; i < 12; ++i) look.update(w, {{}, {}, 1, 0}, plain, kFrame);
    CHECK(w.player.yaw == yaw);  // switched off is off
  }
  {
    World w = facing(6, 0.6f);
    PadLook look;
    const float yaw = w.player.yaw;
    for (int i = 0; i < 12; ++i) look.update(w, {{}, {}, 1, 0}, Controls{}, kFrame);
    CHECK(w.player.yaw == yaw);  // and nobody far off the middle is found
  }
  {  // the view drags over him, and goes some of the way along when he walks
    World w = facing(6, 0), free = facing(6, 0);
    PadLook a, b;
    a.update(w, {{}, {0.4f, 0}, 0, 0}, Controls{}, kFrame);
    b.update(free, {{}, {0.4f, 0}, 0, 0}, plain, kFrame);
    CHECK(std::abs(std::remainder(w.player.yaw - facing(6, 0).player.yaw, 6.2831853f)) < 0.6f * std::abs(std::remainder(free.player.yaw - facing(6, 0).player.yaw, 6.2831853f)));
    World walks = facing(6, 0);
    PadLook follow, still;
    const V3 side = walks.player.right() * 0.02f;
    const float yaw = walks.player.yaw;
    for (int i = 0; i < 20; ++i) {
      follow.update(walks, {{0.6f, 0}, {}, 0, 0}, Controls{}, kFrame);
      walks.guards[1].feet = walks.guards[1].feet + side;
    }
    const float went = -std::remainder(walks.player.yaw - yaw, 6.2831853f), his = std::atan2(0.4f, 6.f);
    CHECK(went > 0.2f * his && went < 0.7f * his);
    World idle = facing(6, 0);
    for (int i = 0; i < 20; ++i) {
      still.update(idle, {}, Controls{}, kFrame);
      idle.guards[1].feet = idle.guards[1].feet + side;
    }
    CHECK(idle.player.yaw == yaw);  // hands off: the view is left alone
  }
  {  // nobody is found through a wall
    World w = facing(6, 0);
    w.player.sector = w.map.findSector("block");
    CHECK(!PadLook::nearest(w).found);
  }

  // --- along the gun
  {
    World w = facing(6, 1.5f);
    for (Guard& g : w.guards) g.health = 0;
    w.player.has[Player::kRevolver] = w.player.has[Player::kWrench] = true;
    w.takeWeapon(Player::kRevolver);
    for (int i = 0; i < 60; ++i) w.step(kFrame, {});
    Input aim;
    aim.aim = true;
    for (int i = 0; i < 30; ++i) w.step(kFrame, aim);
    CHECK(w.player.aim == 1);
    aim.sprint = true, aim.forward = 1;
    for (int i = 0; i < 30; ++i) w.step(kFrame, aim);
    CHECK(w.player.aim == 0);  // nobody aims while sprinting

    // --- a quick blow, and the gun is back
    w.player.sprinting = false;
    w.bash();
    CHECK(w.player.weapon == Player::kWrench);
    CHECK(w.shotTime == w.time);
    const std::string saved = w.save();
    for (int i = 0; i < 90; ++i) w.step(kFrame, {});
    CHECK(w.player.weapon == Player::kRevolver);
    World again(loadMap(maps + "/combat_lab.p98map"));
    again.load(saved);
    CHECK(again.player.weapon == Player::kWrench);
    for (int i = 0; i < 90; ++i) again.step(kFrame, {});
    CHECK(again.player.weapon == Player::kRevolver);
    w.player.has[Player::kWrench] = false;
    w.bash();
    CHECK(w.player.weapon == Player::kRevolver);  // nothing to hit with
  }
  return finish("pad");
}
