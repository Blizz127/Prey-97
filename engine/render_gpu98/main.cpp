// [reconstructed] PreyTech 1998 runtime entry point.
#include <functional>
#include <memory>
#include <optional>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#include "../core/world.hpp"
#include "../render_soft95/prototype_adapter.hpp"
#ifdef PREY_HAS_SDL3
#include <SDL3/SDL_main.h>

#include "../audio/player.hpp"
#include "renderer.hpp"
#endif

namespace {

const char* kUsage = R"(usage: prey_gpu98 [options]
  --game=DIR          the game to run: a folder with game.cfg, maps/ and, if you like,
                      sounds/ (default: game). See docs/ENGINE.md
  --scene=NAME        map from game/maps. demo4_97, the 1997-98 game in the real 1995
                      map, is the default if the original files are found. Made-up
                      places: e3_97, ch01_earth_opening, portal_lab, gravity_lab,
                      service_deck, rip_lab, combat_lab
  --assets95=DIR      the original 1995 files (default: $PREY_ASSET_ROOT, then
                      assets/1995_original next to the game)
  --textures=DIR      pictures of the 1998 version, not part of this project (default:
                      $PREY_TEXTURES98, then textures/ in the game's folder). Without
                      them the textures of 1995 are enlarged
  --map=FILE          load a .p98map file directly
  --prototype95-root=DIR  the 1995 game itself, without anything newer: DEMO4.BSP,
                      DEMO4.BIN and MACT.WAD, with its own movement. Space rises,
                      C sinks, G turns gravity on (then space jumps), V walks
                      through walls
    --demo95=FILE.DMO play a camera flight recorded in 1995; repeats, Esc quits
    --demo95-frame=N  which recorded frame to capture (default 0)
  --check             validate the map and exit; needs no GPU
  --portal-depth=N    portal and mirror recursion limit, 0-8 (default 3)
  --light-bounces=N   bounced light passes, 0-8 (default 3)
  --internal-height=N render at N lines and upscale, e.g. 480
  --no-dither16       full colour instead of 16-bit output with 4x4 Bayer dithering
  --sounds=FOLDER     WAV files to use (default: sounds/ next to the game)
  --voices=DIR        recorded lines and sounds named in the game's voices.cfg (default:
                      $PREY_AUDIO98, $PREY_VOICES, voices/ in the game's folder)
  --voice-set=NAME    whose voice Talon has: new, which tools/generate_voices.py makes, or
                      1998 for the recordings of 1998, with new ones only where there is
                      none (default: new, if those lines are there)
  --graphics=YEAR     1997 for plain light maps; 1999 (default) adds detail textures, shine,
                      shadows, coronas and moving lights. F3 switches
  --voice-speed=N     how fast the new voices speak: 0.6 to 1.5 (default: 1)
  --bob=N             how much the view and the gun move with the steps: 0 to 2 (default: 1)
  --volume=N          0-100 (default 70); 0 turns sound off
  --hud               show the crosshair and meters in captures
  --capture=FILE.bmp  render one frame offscreen and exit
    --size=WxH        capture size (default 1280x720)
    --pose=SECTOR,X,Y,Z,YAW,PITCH   eye position in metres, angles in degrees
    --push=X,Y,Z      then move the player that far, through any portal
    --wait=SECONDS    let time pass first, for things that move
    --mines=YAW,YAW   throw two mines from there in these directions, then wait 1 s
    --weapon=N        hold weapon 1 (revolver) or 2 (energy gun)
    --nuke=MS         launch the energy gun's nuke, then wait so many milliseconds
    --use             open the door in front, then wait 1 s
    --continue        go on from the latest saved game
    --saves=DIR       where saved games are, instead of the usual place
    --shots=N         fire N times, one after another
    --walk=SECONDS    simulate holding forward before the capture
controls: 1, 2, 3 or the mouse wheel change weapons, F5 saves, F9 loads,
          WASD run, shift sprint (no firing), alt walk, mouse look, space jump,
          left mouse fire (or restart when dead),
          right mouse throw a portal mine, throw the second, switch them on,
          middle mouse or F launch the energy gun's nuke, E use (doors, switches; hold at a health station),
          F1 dither, Esc quit
)";

struct Options {
  float bob{1}, voiceSpeed{1};
  std::string graphics{"1999"};
  bool skip{};        // the scene that a level opens with
  std::string event;  // of the level, made to happen before --wait
  std::string game, voices, voiceSet, scene, map, prototypeRoot, assets95, textures, demo, capture, pose, push, mines, sounds;
  bool check{}, hud{};
  std::optional<bool> dither;  // unless asked for: only with the graphics of 1997
  int demoFrame{0}, portalDepth{3}, bounces{3}, internalHeight{0}, width{1280}, height{720}, volume{70}, shots{}, weapon{1}, nuke{-1};
  bool use{}, resume{};
  std::string saves;
  float walk{}, wait{};
};

int integer(const std::string& s, int lo, int hi, const char* what) {
  int v = 0;
  auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
  if (error != std::errc() || end != s.data() + s.size() || v < lo || v > hi)
    throw std::runtime_error(std::string("bad value for ") + what + ": " + s);
  return v;
}

Options parseArgs(int argc, char** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i], value;
    size_t eq = a.find('=');
    if (eq != std::string::npos) {
      value = a.substr(eq + 1);
      a.resize(eq);
    }
    if (a == "--game") o.game = value;
    else if (a == "--scene") o.scene = value;
    else if (a == "--map") o.map = value;
    else if (a == "--prototype95-root") o.prototypeRoot = value;
    else if (a == "--assets95") o.assets95 = value;
    else if (a == "--textures") o.textures = value;
    else if (a == "--demo95") o.demo = value;
    else if (a == "--demo95-frame") o.demoFrame = integer(value, 0, 10000000, "--demo95-frame");
    else if (a == "--check") o.check = true;
    else if (a == "--sounds") o.sounds = value;
    else if (a == "--volume") o.volume = integer(value, 0, 100, "--volume");
    else if (a == "--hud") o.hud = true;
    else if (a == "--dither16") o.dither = true;
    else if (a == "--no-dither16") o.dither = false;
    else if (a == "--capture") o.capture = value;
    else if (a == "--skip") o.skip = true;
    else if (a == "--event") o.event = value;
    else if (a == "--pose") o.pose = value;
    else if (a == "--push") o.push = value;
    else if (a == "--mines") o.mines = value;
    else if (a == "--wait") o.wait = float(integer(value, 0, 600, "--wait"));
    else if (a == "--voices") o.voices = value;
    else if (a == "--voice-set") o.voiceSet = value;
    else if (a == "--graphics") {
      if (value != "1997" && value != "1999") throw std::runtime_error("--graphics is 1997 or 1999");
      o.graphics = value;
    } else if (a == "--voice-speed") o.voiceSpeed = std::clamp(std::stof(value), 0.6f, 1.5f);
    else if (a == "--bob") o.bob = std::clamp(std::stof(value), 0.0f, 2.0f);
    else if (a == "--weapon") o.weapon = integer(value, 1, 3, "--weapon");
    else if (a == "--nuke") o.nuke = integer(value, 0, 20000, "--nuke");
    else if (a == "--use") o.use = true;
    else if (a == "--continue") o.resume = true;
    else if (a == "--saves") o.saves = value;
    else if (a == "--shots") o.shots = integer(value, 0, 60, "--shots");
    else if (a == "--walk") o.walk = float(integer(value, 0, 600, "--walk"));
    else if (a == "--portal-depth") o.portalDepth = integer(value, 0, 8, "--portal-depth");
    else if (a == "--light-bounces") o.bounces = integer(value, 0, 8, "--light-bounces");
    else if (a == "--internal-height") o.internalHeight = integer(value, 16, 8192, "--internal-height");
    else if (a == "--size") {
      size_t x = value.find('x');
      if (x == std::string::npos) throw std::runtime_error("--size needs WxH");
      o.width = integer(value.substr(0, x), 16, 8192, "--size");
      o.height = integer(value.substr(x + 1), 16, 8192, "--size");
    } else if (a == "--run") {  // accepted for old scripts; running is the default
    } else if (a == "--help") {
      std::cout << kUsage;
      std::exit(0);
    } else {
      throw std::runtime_error("unknown option " + a + "\n" + kUsage);
    }
  }
  if (!o.demo.empty() && o.prototypeRoot.empty()) throw std::runtime_error("--demo95 also needs --prototype95-root");
  return o;
}

// What the engine needs to know about a game. Everything else is in its maps.
struct Game {
  std::filesystem::path folder;
  std::string title, start, needs95, startWithout95;  // a level on the 1995 map, and what to use without those files
};

Game loadGame(const Options& o, const char* argv0) {
  namespace fs = std::filesystem;
  std::error_code ignored;
  std::vector<fs::path> places{fs::path(o.game)};
  if (o.game.empty()) {
    places.clear();
    for (fs::path root : {fs::path("."), fs::absolute(argv0, ignored).parent_path(), fs::path(PREY_SOURCE_DIR)}) places.push_back(root / "game");
  }
  for (const fs::path& folder : places) {
    std::ifstream in(folder / "game.cfg");
    if (!in) continue;
    Game g{folder, {}, {}, {}, {}};
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
      line.resize(std::min(line.size(), line.find('#')));
      std::istringstream words(line);
      std::string key, value;
      if (!(words >> key)) continue;
      std::getline(words >> std::ws, value);
      value.resize(value.find_last_not_of(" \t\r") + 1);
      if (key == "title") g.title = value;
      else if (key == "start") g.start = value;
      else if (key == "on_1995_map") g.needs95 = value;
      else if (key == "without_1995") g.startWithout95 = value;
      else throw std::runtime_error((folder / "game.cfg").string() + ":" + std::to_string(number) + ": unknown setting " + key);
    }
    if (g.title.empty() || g.start.empty()) throw std::runtime_error((folder / "game.cfg").string() + ": needs a title and a start map");
    return g;
  }
  throw std::runtime_error("no game.cfg in " + (o.game.empty() ? "game/" : o.game));
}

std::string scenePath(const Game& game, const std::string& scene) {
  std::error_code ignored;
  std::filesystem::path file = game.folder / "maps" / (scene + ".p98map");
  if (std::filesystem::exists(file, ignored)) return file.string();
  throw std::runtime_error("unknown scene: " + scene);
}

// Empty if the original files are not there.
std::string findAssets95(const Options& o, const char* argv0) {
  namespace fs = std::filesystem;
  if (!o.assets95.empty()) return o.assets95;
  std::error_code ignored;
  std::vector<fs::path> places;
  if (const char* set = std::getenv("PREY_ASSET_ROOT")) places.push_back(set);
  for (fs::path root : {fs::path("."), fs::absolute(argv0, ignored).parent_path(), fs::path(PREY_SOURCE_DIR)})
    places.push_back(root / "assets/1995_original");
  for (const fs::path& p : places)
    if (!p.empty() && fs::exists(p / "DEMO4.BSP", ignored)) return p.string();
  return {};
}

[[maybe_unused]] void applyPose(prey::World& world, const std::string& pose) {
  std::istringstream in(pose);
  std::string sector;
  std::getline(in, sector, ',');
  float v[5];
  char comma;
  for (int i = 0; i < 5; ++i)
    if (!(in >> v[i]) || (i < 4 && !(in >> comma))) throw std::runtime_error("--pose needs SECTOR,X,Y,Z,YAW,PITCH");
  int s = world.map.findSector(sector);
  if (s < 0) throw std::runtime_error("--pose: unknown sector " + sector);
  world.player.sector = s;
  world.player.eye = {v[0], v[1], v[2]};
  world.player.yaw = v[3] * 0.01745329252f;
  world.player.pitch = v[4] * 0.01745329252f;
}

[[maybe_unused]] void printEvents(prey::World& world) {
  for (const auto& e : world.events) std::cout << "[event] " << e << std::endl;
  world.events.clear();
}

#ifdef PREY_HAS_SDL3
// The 1995 files do not say how fast they were recorded. 30 frames a second is our choice.
constexpr double kDemoRate = 30;

struct SdlSession {
  explicit SdlSession(bool offscreen) {
    if (offscreen) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());
  }
  ~SdlSession() { SDL_Quit(); }
};

prey::LightOptions lightOptions(const Options& o) {
  prey::LightOptions l;
  l.bounces = o.bounces;
  return l;
}

void printLighting(const prey::Renderer& r) {
  const prey::Lighting& l = r.lighting();
  std::cout << "light maps: " << l.luxels() << " luxels in " << l.width() << "x" << l.height() << ", baked in "
            << int(l.bakeSeconds() * 1000) << " ms\n";
}

int captureFrame(prey::World& world, const Options& o, prey::RenderOptions render) {
  SdlSession sdl(true);
  render.crosshair = o.hud;
  prey::Renderer renderer(nullptr, world, lightOptions(o));
  printLighting(renderer);
  SDL_Surface* frame = renderer.capture(world, render, o.width, o.height);
  bool ok = SDL_SaveBMP(frame, o.capture.c_str());
  SDL_DestroySurface(frame);
  if (!ok) throw std::runtime_error(std::string("save capture: ") + SDL_GetError());
  std::cout << "captured " << o.capture << " driver=" << renderer.driver() << " views=" << renderer.viewsLastFrame()
            << "\n";
  return 0;
}

// sounds/ in the game's folder, the working folder, next to the program, or in the source tree.
std::string soundFolder(const Options& o, const Game& game) {
  namespace fs = std::filesystem;
  if (!o.sounds.empty()) return o.sounds;
  std::error_code ignored;
  if (fs::is_directory(game.folder / "sounds", ignored)) return (game.folder / "sounds").string();
  const char* base = SDL_GetBasePath();
  for (fs::path root : {fs::path("."), fs::path(base ? base : "."), fs::path(PREY_SOURCE_DIR)})
    if (fs::is_directory(root / "sounds", ignored)) return (root / "sounds").string();
  return {};
}

prey::VoiceScript voiceScript(const Game& game) {
  std::ifstream in(game.folder / "voices.cfg");
  return in ? prey::parseVoices(in, (game.folder / "voices.cfg").string()) : prey::VoiceScript{};
}
// Where spoken lines may be.
std::vector<std::string> voiceFolders(const Options& o, const Game& game) {
  if (!o.voices.empty()) return {o.voices};
  std::vector<std::string> out;
  for (const char* name : {"PREY_AUDIO98", "PREY_VOICES"})
    if (const char* set = std::getenv(name)) out.push_back(set);
  out.push_back((game.folder / "voices").string());
  out.push_back((std::filesystem::path(PREY_SOURCE_DIR) / "voices").string());
  return out;
}

using Level = std::unique_ptr<prey::World>;

// Two saved games: the one the player makes, and one from the start of the latest level.
constexpr const char *kQuick = "quick.save", *kAuto = "level.save";
class Saves {
 public:
  explicit Saves(const std::string& folder) : folder_(folder) {
    if (!folder_.empty()) {
      std::error_code ignored;
      std::filesystem::create_directories(folder_, ignored);
    } else if (char* own = SDL_GetPrefPath("Prey97", "Prey97")) {
      folder_ = own;
      SDL_free(own);
    }
  }
  bool write(const char* name, const std::string& scene, const prey::World& world) const {
    if (folder_.empty()) return false;
    // First beside the old one, so that a failure never costs a saved game.
    const std::filesystem::path to = folder_ / name, part = folder_ / (std::string(name) + ".part");
    {
      std::ofstream out(part, std::ios::binary);
      out << scene << "\n" << world.save();
      if (!out.flush()) return false;
    }
    std::error_code failed;
    std::filesystem::rename(part, to, failed);
    return !failed;
  }
  // Returns the level's name, or nothing.
  std::string read(const char* name, std::string& saved) const {
    std::ifstream in(folder_ / name, std::ios::binary);
    std::string scene;
    if (!in || !std::getline(in, scene) || scene.find_first_of("/\\.") != std::string::npos) return {};
    saved.assign(std::istreambuf_iterator<char>(in), {});
    return scene;
  }
  const char* newer() const {
    std::error_code a, b;
    auto quick = std::filesystem::last_write_time(folder_ / kQuick, a), level = std::filesystem::last_write_time(folder_ / kAuto, b);
    return a ? kAuto : b || quick >= level ? kQuick : kAuto;
  }

 private:
  std::filesystem::path folder_;
};

int play(Level level, const Options& o, const Game& game, prey::RenderOptions render, const std::vector<prey::CameraPose>& demo,
         const std::function<Level(const std::string&)>& open) {
  SdlSession sdl(false);
  struct Window {
    SDL_Window* w;
    ~Window() { SDL_DestroyWindow(w); }
  } window{SDL_CreateWindow(game.title.c_str(), 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY)};
  if (!window.w) throw std::runtime_error(std::string("create window: ") + SDL_GetError());
  const bool viewer = level->map.exact95;  // no weapon, meters or sound
  render.bob = viewer ? 0 : o.bob;
  if (viewer) render.crosshair = false;
  std::optional<prey::Renderer> renderer;
  renderer.emplace(window.w, *level, lightOptions(o));
  printLighting(*renderer);
  std::cout << "renderer: SDL_GPU/" << renderer->driver() << "\n";
  int recorded = 0;
  prey::SoundBank bank;
  if (o.volume > 0 && !viewer) bank = prey::loadSounds(soundFolder(o, game), recorded, voiceScript(game), voiceFolders(o, game));
  prey::Voices voices;
  if (o.volume > 0 && !viewer) voices = prey::loadVoices(voiceScript(game), voiceFolders(o, game), o.voiceSet, o.voiceSpeed);
  const size_t spoken = voices.lines.size();
  const std::string cast = voices.set;
  prey::AudioPlayer audio(std::move(bank), float(o.volume) / 100, std::move(voices));
  if (audio.working())
    std::cout << "sound: " << SDL_GetCurrentAudioDriver() << ", " << recorded << " recorded, "
              << (o.volume ? prey::kSoundCount - recorded : 0) << " built in, " << spoken << " spoken lines" << (spoken ? " (" + cast + ")" : "") << "\n";
  else
    std::cout << "sound: off (" << SDL_GetError() << ")\n";
  SDL_SetWindowRelativeMouseMode(window.w, true);

  Saves saves(o.saves);
  std::string scene = o.scene;
  const char* wanted = nullptr;  // a saved game to load
  if (o.resume) wanted = saves.newer();
  else if (!viewer && o.map.empty()) saves.write(kAuto, scene, *level);
  Uint64 hintAt = 0, hintSeen = 0;  // when a scene was asked to be skipped, and when we said how
  Uint64 last = SDL_GetTicksNS(), frames = 0, played = 0, slowest = 0;
  for (bool running = true; running;) {
    prey::World& world = *level;
    // After a death: back to the player's own save if it is from this level, else to its start.
    bool diedWithSave = false;
    if (world.playerDead()) {
      std::string ignored;
      diedWithSave = saves.read(kQuick, ignored) == scene && std::string(saves.newer()) == kQuick;
    }
    prey::Input input;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) running = false;
      // A scene is skipped by pressing Space, Enter or Escape twice. Once, or anything else, only
      // shows how: the key or click that started the game must not cost the opening.
      if (world.inScene() && (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_WHEEL)) {
        const Uint64 now = SDL_GetTicks();
        if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) continue;
        const bool meant = e.type == SDL_EVENT_KEY_DOWN && (e.key.key == SDLK_SPACE || e.key.key == SDLK_RETURN || e.key.key == SDLK_ESCAPE);
        if (meant && hintAt && now - hintAt < 3000) {
          world.skipScene();
          hintAt = hintSeen = 0;
        } else if (world.time > 1) {
          if (meant) hintAt = now;
          hintSeen = now;
        }
        continue;
      }
      if (e.type == SDL_EVENT_MOUSE_MOTION) world.look(e.motion.xrel, e.motion.yrel);
      if (viewer && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) continue;
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (!world.playerDead()) world.pullTrigger();
        else if (world.time - world.diedTime > 1) {
          if (diedWithSave) wanted = kQuick;
          else world.restart();
        }
      }
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT) world.throwMine();
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_MIDDLE) world.launchNuke();
      if (e.type == SDL_EVENT_MOUSE_WHEEL && !viewer && e.wheel.y != 0)
        for (int i = 1; i <= 3; ++i) {  // the next one that the player has
          auto next = prey::Player::Weapon((int(world.player.weapon) + (e.wheel.y < 0 ? i : 3 - i)) % 3);
          if (!world.player.has[next]) continue;
          world.takeWeapon(next);
          break;
        }
      if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        if (e.key.key == SDLK_ESCAPE) running = false;
        if (viewer) {
          if (e.key.key == SDLK_G) world.gravity95 = !world.gravity95;
          if (e.key.key == SDLK_V) world.ghost95 = !world.ghost95;
          if (e.key.key == SDLK_SPACE) world.jump95();
          continue;
        }
        if (e.key.key == SDLK_F) world.launchNuke();
        if (e.key.key == SDLK_E) world.use();
        if (e.key.key == SDLK_1) world.takeWeapon(prey::Player::kRevolver);
        if (e.key.key == SDLK_2) world.takeWeapon(prey::Player::kBlaster);
        if (e.key.key == SDLK_3) world.takeWeapon(prey::Player::kWrench);
        if (e.key.key == SDLK_F5 && !world.playerDead()) {
          bool ok = saves.write(kQuick, scene, world);
          world.say(ok ? "Saved." : "The game could not be saved.");
        }
        if (e.key.key == SDLK_F9) wanted = kQuick;
        if (e.key.key == SDLK_F3) {
          render.rich = !render.rich;
          world.say(render.rich ? "Graphics of 1999." : "Graphics of 1997.");
        }
        if (e.key.key == SDLK_F1) render.dither16 = !render.dither16;
        if (e.key.key == SDLK_F2) { world.player.fastFire = !world.player.fastFire; world.events.push_back(world.player.fastFire ? "fast fire on" : "fast fire off"); }
      }
    }
    const bool* k = SDL_GetKeyboardState(nullptr);
    // The energy gun keeps firing while the button is down.
    if (!viewer && !world.inScene() && k[SDL_SCANCODE_E]) world.keepUsing(float(double(SDL_GetTicksNS() - last) * 1e-9));
    if (!viewer && !world.inScene() && world.player.weapon == prey::Player::kBlaster && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK)) world.pullTrigger();
    input.forward = float(k[SDL_SCANCODE_W]) - float(k[SDL_SCANCODE_S]);
    input.strafe = float(k[SDL_SCANCODE_D]) - float(k[SDL_SCANCODE_A]);
    input.jump = k[SDL_SCANCODE_SPACE];
    input.sprint = k[SDL_SCANCODE_LSHIFT];
    input.walk = k[SDL_SCANCODE_LALT];
    input.rise = viewer && !world.gravity95 ? float(k[SDL_SCANCODE_SPACE]) - float(k[SDL_SCANCODE_C]) : 0.0f;
    Uint64 now = SDL_GetTicksNS();
    world.step(float(double(now - last) * 1e-9), input);
    last = now;
    printEvents(world);
    if (!viewer) audio.update(world);
    if (!demo.empty()) render.camera = demo[size_t(double(world.time) * kDemoRate) % demo.size()];
    render.skipHint = hintSeen ? std::clamp(6 - float(SDL_GetTicks() - hintSeen) / 500, 0.0f, 1.0f) : 0.0f;
    renderer->drawToWindow(world, render);
    ++frames;
    if (frames > 5) slowest = std::max(slowest, SDL_GetTicksNS() - now);
    played += SDL_GetTicksNS() - now;
    if (!world.leaveFor.empty() || wanted) {
      std::string to = world.leaveFor, saved;
      const prey::Kit kit = world.kit();
      if (wanted) {
        to = saves.read(wanted, saved);
        wanted = nullptr;
        if (to.empty()) {
          world.say("There is no saved game.");
          continue;
        }
      }
      Level next = open(to);
      if (saved.empty()) next->arrive(kit);
      else {
        try {
          next->load(saved);
        } catch (const std::exception& e) {
          // The levels have changed since. Losing the place in one is better than losing the game.
          std::cout << "load: " << e.what() << "\n";
          next = open(to);
          saved.clear();
          next->say("The game has been updated since that was saved. This is the start of the same place.");
        }
      }
      renderer.reset();  // before the level that it refers to
      level = std::move(next);
      scene = to;
      if (saved.empty()) saves.write(kAuto, scene, *level);
      renderer.emplace(window.w, *level, lightOptions(o));
      printLighting(*renderer);
      last = SDL_GetTicksNS();
    }
  }
  if (frames) std::cout << "frames: " << frames << ", " << double(played) / double(frames) * 1e-6 << " ms each (" << renderer->movingMs() << " for figures and effects), slowest " << double(slowest) * 1e-6 << " ms\n";
  return 0;
}
#endif

}  // namespace

int main(int argc, char** argv) {
  try {
    Options o = parseArgs(argc, argv);
    const std::string assets = findAssets95(o, argv[0]);
    const Game game = loadGame(o, argv[0]);
    if (o.scene.empty()) o.scene = assets.empty() && game.start == game.needs95 && !game.startWithout95.empty() ? game.startWithout95 : game.start;
    std::string path = !o.prototypeRoot.empty() ? o.prototypeRoot + "/DEMO4.BSP" : o.map.empty() ? scenePath(game, o.scene) : o.map;
    prey::Base95 base;
    if (!assets.empty()) base = [&] { return prey::loadPrototypeMap(assets, false); };
    auto open = [&](const std::string& path) {
      prey::Map loaded = o.prototypeRoot.empty() ? prey::loadMap(path, base) : prey::loadPrototypeMap(o.prototypeRoot);
      std::string sample;  // a picture that the folder must have
      for (const prey::Material& m : loaded.materials)
        if (m.file != "-") sample = m.file;
      if (!loaded.reskins.empty()) sample = loaded.reskins[0].file;
      if (!sample.empty()) {
        std::error_code ignored;
        const char* set = std::getenv("PREY_TEXTURES98");
        for (const std::filesystem::path& dir : {std::filesystem::path(o.textures), std::filesystem::path(set ? set : ""), game.folder / "textures"})
          if (loaded.pictures.empty() && !dir.empty() && std::filesystem::exists(dir / sample, ignored)) loaded.pictures = dir.string();
        if (loaded.pictures.empty() && !o.textures.empty()) throw std::runtime_error("no " + sample + " in " + o.textures);
        std::cout << "textures of 1998: " << (loaded.pictures.empty() ? "none, using stand-ins" : loaded.pictures) << "\n";
      }
      loaded.models = (game.folder / "models").string();
      auto world = std::make_unique<prey::World>(std::move(loaded));
      const prey::Map& m = world->map;
      std::cout << "map " << path << ": " << m.sectors.size() << " sectors, " << m.portals.size() << " portals, "
                << m.mirrors.size() << " mirrors, " << m.lights.size() << " lights, " << m.walls.size() << " walls, "
                << m.triggers.size() << " triggers, " << m.creatures.size() << " creatures, " << m.rips.size() << " rips, "
                << m.guards.size() << " guards\n";
      return world;
    };
    auto level = open(path);
    [[maybe_unused]] prey::World& world = *level;
    if (o.check) return 0;
#ifdef PREY_HAS_SDL3
    if (!o.pose.empty()) applyPose(world, o.pose);
    if (o.skip) {
      world.step(1 / 60.f, {});
      world.skipScene();
    }
    if (!o.event.empty()) world.happen(o.event);
    for (int i = 0; i < int(o.wait * 60); ++i) world.step(1 / 60.f, {});
    if (!o.mines.empty()) {
      std::istringstream in(o.mines);
      float yaw[2], back[2] = {world.player.yaw, world.player.pitch};
      char c;
      if (!(in >> yaw[0] >> c >> yaw[1])) throw std::runtime_error("--mines needs YAW,YAW");
      for (float y : yaw) {
        world.player.yaw = y * 0.01745329252f;
        world.player.pitch = -0.5f;
        world.throwMine();
        for (int i = 0; i < 60; ++i) world.step(1 / 60.f, {});
      }
      world.throwMine();  // the third time switches them on
      for (int i = 0; i < 30; ++i) world.step(1 / 60.f, {});
      world.player.yaw = back[0];
      world.player.pitch = back[1];
    }
    if (!o.push.empty()) {
      std::istringstream in(o.push);
      prey::V3 d;
      char c1, c2;
      if (!(in >> d.x >> c1 >> d.y >> c2 >> d.z)) throw std::runtime_error("--push needs X,Y,Z");
      world.push(d);
    }
    if (o.weapon != 1 || o.nuke >= 0 || o.shots) world.player.has[0] = world.player.has[1] = world.player.has[2] = true;  // to look at them
    if (o.shots && o.weapon == 1) world.takeWeapon(prey::Player::kRevolver);
    if (o.weapon != 1) {
      world.takeWeapon(o.weapon == 2 ? prey::Player::kBlaster : prey::Player::kWrench);
      for (int i = 0; i < 40; ++i) world.step(1 / 60.f, {});
    }
    if (o.use) {
      world.use();
      for (int i = 0; i < 60; ++i) world.step(1 / 60.f, {});
    }
    if (o.nuke >= 0) {
      world.takeWeapon(prey::Player::kBlaster);
      for (int i = 0; i < 40; ++i) world.step(1 / 60.f, {});
      world.launchNuke();
      for (int i = 0; i < o.nuke / 10; ++i) world.step(.01f, {});
    }
    for (int i = 0; i < o.shots; ++i) {  // the capture catches the last one as it goes off
      while (i && world.time < world.player.readyAt) world.step(1 / 60.f, {});
      world.pullTrigger();
    }
    for (int i = 0; i < int(o.walk * 60); ++i) world.step(1 / 60.f, {1, 0, false});
    printEvents(world);
    prey::RenderOptions render;
    render.portalDepth = o.portalDepth;
    render.internalHeight = o.internalHeight;
    render.rich = o.graphics == "1999";
    render.dither16 = o.dither.value_or(!render.rich);
    if (world.map.exact95) render.dither16 = false;  // it already has only 256 colours
    std::vector<prey::CameraPose> demo;
    if (!o.demo.empty()) {
      demo = prey::loadPrototypeDemo(o.demo);
      std::cout << "demo " << o.demo << ": " << demo.size() << " frames\n";
      if (size_t(o.demoFrame) >= demo.size()) throw std::runtime_error("--demo95-frame is past the end");
      render.camera = demo[size_t(o.demoFrame)];
    }
    if (!o.capture.empty()) return captureFrame(world, o, render);
    auto next = [&](const std::string& name) {
      std::string to = name;  // without the original files, levels built on the 1995 map cannot be entered
      if (assets.empty() && to == game.needs95 && !game.startWithout95.empty()) to = game.startWithout95;
      return open(scenePath(game, to));
    };
    return play(std::move(level), o, game, render, demo, next);
#else
    std::cerr << "error: built without SDL3, so nothing can be drawn. Install SDL3 or configure with "
                 "-DPREY_FETCH_DEPS=ON. --check works without it.\n";
    return 3;
#endif
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}
