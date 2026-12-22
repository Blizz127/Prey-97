// Game simulation: player movement, portal traversal, triggers, breakable walls.
// Has no rendering or platform dependency, so all of it is unit-testable.
#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "map.hpp"
#include "sound.hpp"

namespace prey {

constexpr float kPlayerRadius = 0.35f;
constexpr float kPlayerHeight = 1.8f;
constexpr float kEyeHeight = 1.7f;
constexpr float kStepHeight = 0.45f;   // stairs up to this high are walked up
constexpr float kWalkable = 0.7f;      // steepest floor: about 45 degrees

// The 1997 design names these hit locations: a head hit hurts more, an arm hit
// less. It gives no numbers, so all of the ones below are ours.
enum class Zone { kHead, kTorso, kArm, kLeg };
constexpr float zoneFactor(Zone z) { return z == Zone::kHead ? 2.0f : z == Zone::kTorso ? 1.0f : 0.65f; }
constexpr float kPlayerHealth = 100;
constexpr float kGuardHealth = 70;
// The beasts of the reservation: only that they are there is documented.
constexpr float kBeastHealth = 55;
constexpr float kBeastBite = 13;
constexpr float kBeastSpeed = 4.3f;      // nobody outruns it
constexpr float kBeastLeap = 7.0f;       // metres per second
constexpr float kWrenchDamage = 20, kCrowbarDamage = 34, kSwingTime = 0.55f, kSwingReach = 1.7f;
constexpr float kStationCharge = 60, kStationRate = 22;  // points, and per second
constexpr float kShotDamage = 25;
constexpr float kBoltDamage = 12;
constexpr int kCylinder = 6;             // documented: six shots, then it reloads by itself
constexpr float kShotInterval = 0.4f;
constexpr float kReloadTime = 1.8f;
// The energy gun. That it fires slow pulses with a kinetic punch, and runs on batteries, is
// documented. The numbers, and that its battery refills by itself, are ours.
constexpr float kPulseDamage = 16;
constexpr float kPulseInterval = 0.17f;
constexpr float kPulseCost = 1 / 30.0f;      // of the battery
constexpr float kBatteryRefill = 1 / 14.0f;  // per second, after a second's rest
constexpr float kSwitchTime = 0.45f;
// The tactical nuke: that some weapon has it as its second mode is documented, nothing else.
constexpr float kNukeCost = 0.9f;            // of the battery
constexpr float kNukeRadius = 6;
constexpr float kNukeDamage = 170;
constexpr float kStride = 0.748f;        // metres per footstep, matching the leg animation
// The document lets the heartbeat's speed tell the player's health. Beats per second.
constexpr float heartRate(float health) { return 1.1f + 1.6f * (1 - health / kPlayerHealth); }

// Walk, run, sprint and jump height are the figures in the team's 1997 design
// document (3, 6 and 10 ft/s, 4 ft). See docs/EVIDENCE.md.
struct Movement {
  float walk{0.9144f}, run{1.8288f}, sprint{3.048f};
  float jumpHeight{1.2192f};
  float gravity{9.81f};  // not documented; ordinary Earth gravity
};

struct Input {
  float forward{}, strafe{};  // -1..1; strafe is positive to the right
  bool jump{}, walk{}, sprint{};  // running is the default gait
  float rise{};                   // -1..1, only in the 1995 map
  bool aim{};                     // looks along the gun: closer, slower on foot
};

// The eye is the reference point: rooms switch exactly when it crosses a portal.
struct Player {
  int sector{};
  V3 eye, velocity;
  // Rotation from the player's own axes to the world. Its third column is the
  // player's up; gravity pulls the other way. Portals rotate it, so yaw and
  // pitch, which are relative to it, never jump. Always axis-aligned, and its
  // up always matches the room: gravity belongs to rooms, not to the player.
  M4 frame;
  float yaw{}, pitch{};
  bool grounded{}, sprinting{}, fastFire{};
  float health{kPlayerHealth};
  enum Weapon { kRevolver, kBlaster, kWrench, kNothing } weapon{kRevolver};
  bool has[3]{true, true, true};
  bool crowbar{};  // hits harder than the wrench that it replaces
  bool mines{true};  // has the portal mines
  float aim{};       // 0..1: from the hip, or along the gun
  int rounds{kCylinder};
  float battery{1};
  int pulses{};     // fired so far; the barrels take turns
  float readyAt{};  // when the weapon in hand can fire next
  float switchedAt{-100};
  float walked{};  // distance covered on foot, drives the leg animation
  float bounce{};   // 0 standing, 1 running: how much the view bobs
  float stepLag{};  // how far the drawn eye trails behind after a stair; fades out

  V3 up() const { return direction(frame, {0, 0, 1}); }
  V3 viewEye() const { return eye - up() * stepLag; }
  // Up and down with the steps, lowest when a foot lands.
  float bob() const { return bounce * 0.034f * (std::abs(std::sin(walked / kStride * 3.14159265f)) - 0.64f); }
  V3 feet() const { return eye - up() * kEyeHeight; }
  V3 forward() const { return direction(frame, forwardFrom(yaw, pitch)); }
  V3 heading() const { return direction(frame, forwardFrom(yaw, 0)); }  // forward without pitch
  V3 right() const { return cross(heading(), up()); }
  Box body() const;
};

struct RayHit {
  int sector{};
  V3 position;
  float distance{};
  int wall{-1};  // destructible wall index, or -1 for anything else
  V3 normal;     // of the surface that was hit
  int portalsCrossed{};
  bool self{};   // hit the player
  int guard{-1};
  int door{-1};
  Zone zone{Zone::kTorso};
  M4 turned;     // rotation picked up from the portals on the way
};

// What a ray can hit besides the level.
struct Targets {
  bool guards{}, player{};
  // Whose shot it is: nobody hits themselves before the first portal.
  bool byPlayer{};
  int byGuard{-1};
};

// The first enemy, after the document's humanoid Guard: a basic grunt that uses
// technology. The states follow its list; Alert is our addition.
struct Guard {
  enum State { kStasis, kAlert, kAttack, kSeek, kPain, kDying, kDead };
  int sector{};
  V3 feet, velocity;
  float yaw{};
  float health{kGuardHealth};
  State state{kStasis};
  float since{};        // when the state began
  bool grounded{};
  float walked{};
  float nextLook{}, nextShot{}, painFreeUntil{};
  float charge{-1};     // 0..1 while about to shoot, else -1
  bool sees{};
  V3 aim;               // where the player appears to be, possibly through a portal
  float seenAt{-100};
  float weave{1}, nextWeave{};  // side to side, as it closes in
  float hurtAt{-100};
  bool beast{};
  bool present{true};  // false: waits to be brought
  int group{-1};
  bool alive() const { return present && state != kDying && state != kDead; }
};

struct Bolt {
  int sector{}, owner{};  // which guard fired it, or -1: the player
  V3 position, velocity;
  float born{};
  int portalsCrossed{};
  V3 drawnOff{};  // drawn this far off its path at first, so that it seems to leave the barrel
  bool nuke{};
};

struct Impact {
  int sector{};
  V3 position, normal;
  float at{};
  bool flesh{}, pulse{};
};

struct Blast {
  int sector{};
  V3 position;
  float radius{}, at{};
};

// A stain that stays: blood, a bullet hole, burnt ground.
struct Decal {
  enum Kind { kBlood, kHole, kScorch } kind{};
  int sector{};
  V3 center, normal;
  std::vector<V3> rim;  // counter-clockwise from the front
  int wall{-1};         // on this breakable thing
  uint32_t id{};
};

// A piece of something that broke.
struct Chunk {
  int sector{}, wall{};
  V3 position, velocity, size;
  M4 turn;
  V3 axis;
  float spin{}, born{};
  bool resting{};
  uint32_t id{};
};

struct DoorState {
  float open{};  // 0..1
  bool opening{}, locked{};
};

// A free-standing portal as it is right now.
struct Rip {
  int sector{}, link{};
  PortalFrame frame;
  float half{};
  M4 through;
  bool rings{};  // then the opening is round

  // Seen from behind it "doesn't even exist", as its makers said.
  bool faces(V3 eye) const { return dot(frame.center - eye, frame.normal) > 0; }

  bool opensAt(V3 p) const {
    float side = dot(p - frame.center, frame.right), high = dot(p - frame.center, frame.up);
    return rings ? side * side + high * high < half * half : std::abs(side) < half && std::abs(high) < half;
  }
};

struct Mine {
  int sector{};
  V3 position, velocity, facing;
  bool armed{};
};

// What the player brings from one level to the next.
struct Person {
  enum State { kWaits, kStands, kRuns, kFallen, kTaken, kGone } state{kStands};
  V3 feet, goal, from;
  float glides{};  // seconds that the way to the goal takes, if it glides
  float yaw{}, since{}, walked{};
};
constexpr float kPersonSpeed = 2.9f;
// A scene that the player watches: one shot after another, with nothing to do but skip it.
struct Shot {
  int script{-1};  // the line of the map that describes it
  float start{}, seconds{};
  float held{};  // and as much longer, because somebody is still speaking
};
constexpr float kTakenTime = 3.6f;  // from the light around them to nothing left

struct Gas {
  float level{};  // 0..1
  int flow{};     // 1 while it fills the room, -1 while it leaves
};
constexpr float kGasFills = 16.0f;  // seconds
constexpr float kFadeTime = 2.5f;

struct Kit {
  float health{kPlayerHealth}, battery{1};
  Player::Weapon weapon{Player::kRevolver};
  int rounds{kCylinder};
  bool has[3]{true, true, true}, crowbar{}, mines{true};
  std::vector<std::string> carried;
};

class World {
 public:
  explicit World(Map map);

  void look(float mouseRight, float mouseDown);
  void step(float dt, const Input& input);
  // Moves the player by a world-space offset through normal collision and portals.
  void push(V3 offset);
  static constexpr float kEndless = 1e30f;
  RayHit trace(int sector, V3 origin, V3 dir, float range = kEndless, Targets targets = {}) const;
  // One shot along the view, if the player is able to shoot at all.
  RayHit fire();
  // The trigger: fire() limited by the revolver's six rounds and rate of fire.
  void pullTrigger();
  void takeWeapon(Player::Weapon w);
  // Starts the level over, after a death, with what the player came with.
  void restart();
  Kit kit() const;
  void arrive(const Kit& kit);
  // Everything that has changed since the level began. Only for the same map and version of the
  // game: load() throws std::runtime_error for anything else, and then changes nothing.
  std::string save() const;
  void load(const std::string& saved);
  bool playerDead() const { return player.health <= 0; }
  bool reloading() const { return player.weapon == Player::kRevolver && player.rounds == 0; }
  void hurtPlayer(float amount, V3 push, bool viaPortal);
  enum class Blow { kShot, kHead, kUpClose, kBlast };
  void hurtGuard(int guard, float amount, V3 from, Blow how = Blow::kShot);
  Box guardBody(const Guard& g) const;
  M4 guardPlace(const Guard& g) const;  // standing space at the feet to the world

  Map map;
  Player player;
  Movement movement;
  // One button, three steps: throw a portal mine, throw the second, switch them on. Then a
  // linked pair of rips opens. The next throw closes it and starts a new pair.
  void throwMine();
  bool minesOpen() const { return minesOpened_ >= 0; }
  // The second mode of the energy gun.
  void launchNuke();
  // Uses what is in front of the player: a door or a switch.
  void use();
  // While the key is held: a health station gives what it has.
  void keepUsing(float dt);
  // Makes everything happen that the map ties to this event.
  void happen(const std::string& event);
  bool carries(const std::string& item) const;
  // Hurts everyone and breaks everything around, also through portals nearby.
  void explode(int sector, V3 position, float radius, float damage);
  Box doorBox(int door, bool open) const;
  float doorAngle(int door) const;  // radians, counter-clockwise from above

  std::vector<Rip> rips;    // those of the map, then the mines' pair if open
  std::vector<Mine> mines;  // at most two
  std::vector<Guard> guards;
  std::vector<Person> people;
  std::vector<Gas> gas;  // per room
  Shot shot;
  bool inScene() const { return shot.script >= 0 && time < shot.start + shot.seconds + shot.held; }
  void sceneCamera(V3& eye, V3& look, int& sector) const;
  void skipScene();  // what would have happened meanwhile happens at once
  bool spared{};  // beaten rather than killed: the event `beaten` happens instead of death
  float darkAt{-1};      // when the picture began to fade, or -1
  float wokeAt{-100};    // and when it came back
  float dark() const { return darkAt < 0 ? std::clamp(1 - (time - wokeAt) / 1.2f, 0.0f, 1.0f) : std::min((time - darkAt) / kFadeTime, 1.0f); }
  std::vector<Bolt> bolts;
  std::vector<Impact> impacts;
  std::vector<Blast> blasts;
  std::vector<Decal> decals;
  std::vector<Chunk> chunks;
  std::vector<DoorState> doors;
  std::vector<bool> itemTaken, switchUsed;
  std::vector<float> stationCharge;
  std::vector<std::string> carried;  // names of items, also of those from earlier levels
  std::string message;               // on screen
  float messageAt{-100}, messageFor{5};
  struct Spoken { std::string line, who, recording, words; };
  std::vector<Spoken> spoken;  // since the last look; whoever plays sounds takes them
  void speak(const Script& line);
  // Until when somebody speaks. First a guess from the number of words; whoever plays the sound
  // corrects it. Scenes and further lines wait for it, so any voice sets its own pace.
  float talkingUntil{-100};
  bool talking() const { return !skipping_ && time < talkingUntil; }
  // Hits with the wrench without putting the gun away.
  void bash();
  bool pad{};  // texts that name a key name the controller's button instead
  void turn(float left, float up);  // the view, in radians
  bool cutShort{};  // the scene was skipped: whoever plays sounds stops the voice, and clears this
  // A level with lines of its own says what there is to say about its beginning and end.
  bool tellsStory() const;
  void say(const std::string& text);
  std::string leaveFor;  // the next map, once the player has walked into an exit
  // For the crosshair and screen: when the last shot landed, and when it hurt.
  float hitTime{-100}, hurtTime{-100}, diedTime{-100}, shotTime{-100};
  bool lastHitHead{}, lastHurtViaPortal{};
  std::vector<int> wallHealth;
  std::vector<bool> triggerFired;
  Heard hear(int sector, V3 position) const;
  bool clearLine(int sector, V3 a, V3 b) const;  // nothing solid in between
  std::vector<SoundEvent> sounds;  // like events: the host drains it
  std::vector<Cue> cues;           // the same, for voices
  float heart{};                   // position in the current heartbeat, 0..1
  std::vector<std::string> events;  // appended to; the host drains it
  float time{};
  int portalCrossings{};
  // The 1995 map only. Its program starts without gravity.
  void jump95();
  bool gravity95{}, ghost95{};  // ghost: fly through walls (our addition)

 private:
  void step95(float dt, const Input& input);
  float pending95_{};  // time not yet used by a full update
  V3 velocity95_;      // map units per update
  void emit(Sound s, int sector, V3 position, float volume = 1);
  void emitOwn(Sound s, float volume = 1);
  Heard hearFrom(int earSector, V3 ear, int sector, V3 position, int portals) const;
  void addImpact(const RayHit& hit);
  void updateGuard(int index, float dt);
  bool findPlayer(const Guard& g, V3& seenAs) const;
  bool hears(const Guard& g) const;
  void setState(Guard& g, Guard::State s);
  void moveGuard(int index, V3 wish, float dt);
  bool slideGuard(int index, int axis, float delta);
  const Portal* guardDoorway(const Guard& g, int axis, bool maxSide) const;
  void followThrough(int index, const Portal& p);
  V3 wayTo(const Guard& g, V3 goal) const;
  void updateBolts(float dt);
  void updateChunks(float dt);
  void updateDoors(float dt);
  void updateEvents(float dt);
  void updatePeople(float dt);
  void hitWall(int wall, int shots, V3 position, V3 along);
  void breakWall(int wall, V3 along);
  void blastRoom(int sector, V3 position, float reach, float radius, float damage, int portals);
  void stain(Decal::Kind kind, int sector, V3 from, V3 dir, float range, float size);
  void bleed(int sector, V3 position, V3 along);
  // Calls visit(solid, wall index or -1, door index or -1) for what can move or break in a room.
  template <class F> void loose(int sector, F&& visit) const {
    for (size_t i = 0; i < map.walls.size(); ++i)
      if (map.walls[i].sector == sector && wallHealth[i] > 0) visit(wallSolids_[i], int(i), -1);
    for (size_t i = 0; i < doors.size(); ++i)
      if (map.doors[i].sector == sector && (doors[i].open < 0.05f || doors[i].open > 0.95f)) visit(doorSolids_[i * 2 + (doors[i].open > 0.5f)], -1, int(i));
  }
  void soundAlarm(int sector);
  float random();
  void updateRips();
  void moveMine(Mine& mine, float dt);
  bool settle(Mine& mine, V3 floor) const;
  bool roomFor(const Player& p, float tolerance) const;
  void crossRips(V3 oldEye, const std::vector<Rip>& before);
  bool enterRip(const Rip& rip);
  enum class Move { kFree, kBlocked, kCrossed };

  void substep(float dt, const Input& input);
  // With mayCross false the player stays put, half way, instead of changing room.
  Move moveAxis(int axis, float delta, bool mayCross = true);
  bool stepUp(int axis, int vertical, float delta, V3 velocity);
  void stepDown(int vertical);
  Hit sweepSolids(V3 motion, const Portal* doorway) const;
  void stopAtFarSide(int axis, float delta);
  void block(int axis, float delta);
  void hitSurface(int axis, float delta, V3 normal);
  void enter(const Portal& p);
  bool fits(const Portal& p) const;
  const Portal* occupiedPortal() const;

  float minesOpened_{-1};
  struct Pending { int sector; V3 position; float radius; };
  std::vector<Pending> pending_;  // things that blow up in the next step
  std::vector<Solid> doorSolids_;  // closed, open, for each door
  uint32_t made_{};
  std::vector<std::string> past_;  // events so far
  std::vector<std::pair<float, std::string>> timers_;
  bool started_{};
  // Only for remarks, so not saved.
  float lastKill_{-100}, lastHeal_{-100}, lastFlat_{-100}, still_{};
  V3 lookedAt_;
  bool skipping_{};
  float bashEnds_{-1};
  Player::Weapon before_{Player::kNothing};  // what he held before he hit out
  int lastLine_{-1};  // the script that spoke last
  void sayInTurn(int script);
  bool waitsForVoice(const std::string& event) const;
  void watchIdle(float dt, const Player& before);
  void swing();
  float updateBeast(int index, float dt, float distance, float facing);
  void happenLater(const std::string& event);
  void take(int item);
  std::vector<Solid> wallSolids_;
  std::vector<Box> guardBoxes_;  // living guards, as the player bumps into them
  std::vector<int> guardSectors_;
  uint32_t seed_{1};
  std::optional<Kit> arrived_;
  template <class A> void everything(A& a);
};

}  // namespace prey
