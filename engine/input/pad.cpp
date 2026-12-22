#include "pad.hpp"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>

namespace prey {

Controls readControls(std::istream& in) {
  Controls c;
  std::string line, name;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    int value = 0;
    if (!(words >> name >> value)) continue;
    if (name == "look") c.look = std::clamp(value, 1, 10);
    if (name == "mouse") c.mouse = std::clamp(value, 1, 10);
    if (name == "invert") c.invert = value != 0;
    if (name == "assist") c.assist = std::clamp(value, 0, 2);
    if (name == "rumble") c.rumble = value != 0;
  }
  return c;
}

void writeControls(std::ostream& out, const Controls& c) {
  out << "look " << c.look << "\nmouse " << c.mouse << "\ninvert " << c.invert << "\nassist " << c.assist << "\nrumble " << c.rumble << "\n";
}

Stick deadzone(Stick raw, float inner, float outer) {
  const float size = std::hypot(raw.x, raw.y);
  if (size <= inner) return {};
  const float scale = std::min((size - inner) / (outer - inner), 1.0f) / size;
  return {raw.x * scale, raw.y * scale};
}

PadLook::Mark PadLook::nearest(const World& world) {
  Mark best;
  best.off = 0.35f;  // 20 degrees
  const Player& p = world.player;
  const V3 ahead = p.forward(), right = p.right(), up = cross(right, ahead);
  for (size_t i = 0; i < world.guards.size(); ++i) {
    const Guard& g = world.guards[i];
    if (!g.alive() || g.sector != p.sector) continue;
    const V3 body = g.feet + p.up() * (g.beast ? 0.62f : 1.25f), to = body - p.eye;
    const float far = length(to), along = dot(to, ahead);
    if (far > 40 || along <= 0.2f) continue;
    const float yaw = std::atan2(dot(to, right), along), pitch = std::atan2(dot(to, up), along), off = std::hypot(yaw, pitch);
    if (off >= best.off || !world.clearLine(p.sector, p.eye, body)) continue;
    best = {true, int(i), yaw, pitch, off, std::atan((g.beast ? 0.55f : 0.36f) / far)};
  }
  return best;
}

void PadLook::update(World& world, const PadState& state, const Controls& c, float dt) {
  if (world.inScene() || world.playerDead()) {
    rim_ = snap_ = 0;
    held_ = -1;
    return;
  }
  const Stick s = deadzone(state.right, 0.14f);
  const float tilt = std::hypot(s.x, s.y), aim = world.player.aim;
  rim_ = tilt > 0.97f ? rim_ + dt : 0;
  // Fine near the middle, quick at the rim, and quicker still if it is held there.
  const float curve = tilt > 0 ? (0.30f * tilt + 0.70f * tilt * tilt * tilt) / tilt : 0;
  float speed = 1.15f + 0.42f * float(c.look - 1);                              // radians a second at the rim
  speed *= 1 + 0.55f * std::clamp((rim_ - 0.12f) / 0.35f, 0.0f, 1.0f) * (1 - aim);
  speed *= 1 - 0.52f * aim;

  float yaw = -s.x * curve * speed * dt, pitch = -s.y * curve * speed * 0.72f * dt * (c.invert ? -1.0f : 1.0f);
  const Mark m = c.assist ? nearest(world) : Mark{};
  const float strength = c.assist == 2 ? 1.0f : 0.5f, bubble = m.wide * 1.9f + 0.012f;
  const bool acting = tilt > 0 || std::hypot(state.left.x, state.left.y) > 0.2f || aim > 0;
  if (m.found && m.off < bubble && world.player.weapon < Player::kWrench) {
    const float slow = 1 - 0.55f * strength;  // the view drags where somebody is
    yaw *= slow;
    pitch *= slow;
    // And goes along with them, some of the way, as long as the player does something.
    if (held_ == m.guard && acting) {
      yaw -= std::clamp(m.yaw - lastYaw_, -0.05f, 0.05f) * 0.45f * strength;
      pitch += std::clamp(m.pitch - lastPitch_, -0.05f, 0.05f) * 0.30f * strength;
    }
  }
  // Raising the gun beside somebody finds them.
  const bool aiming = state.aim > 0.35f;
  if (aiming && !aimed_ && m.found && m.off < 0.14f && world.player.weapon < Player::kWrench) snap_ = 0.14f;
  aimed_ = aiming;
  if (snap_ > 0 && m.found) {
    const float part = std::min(dt / snap_, 1.0f) * strength;
    if (m.off > m.wide * 0.5f) {
      yaw -= m.yaw * part;
      pitch += m.pitch * part;
    }
    snap_ -= dt;
  }
  held_ = m.found ? m.guard : -1;
  world.turn(yaw, pitch);
  // Where they are now, seen from the turned view: what they move by themselves is what counts.
  const Mark after = held_ >= 0 ? nearest(world) : Mark{};
  if (after.found && after.guard == held_) {
    lastYaw_ = after.yaw;
    lastPitch_ = after.pitch;
  } else {
    held_ = -1;
  }
}

}  // namespace prey
