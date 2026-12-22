// [reconstructed] SDL_GPU renderer: stencil-recursive portals, mirror floors,
// vertex lighting, linear fog and optional RGB565 dithering.
#pragma once
#include <SDL3/SDL.h>

#include <array>
#include <optional>
#include <unordered_map>
#include <vector>

#include "model.hpp"
#include "scene.hpp"

namespace prey {

struct RenderOptions {
  int portalDepth{3};
  int internalHeight{0};  // 0 = same as output; otherwise nearest-neighbour upscaled
  bool dither16{};
  bool crosshair{true};
  bool rich{true};          // detail textures, shine, shadows, coronas: what 1998 and 1999 added
  float bob{1};             // how much the view and the gun move with the steps
  struct Menu { std::string title; std::vector<std::string> lines; int at{}; };
  std::optional<Menu> menu;  // over the picture, which stands still
  std::string skipWords{"Press SPACE twice to skip"};
  float skipHint{};         // 0..1: how clearly to say how a scene is skipped
  std::optional<CameraPose> camera;  // look from here instead of from the player
};

class Renderer {
 public:
  // window may be null for offscreen capture. Throws std::runtime_error.
  Renderer(SDL_Window* window, const World& world, LightOptions light = {});
  ~Renderer();
  Renderer(const Renderer&) = delete;
  Renderer& operator=(const Renderer&) = delete;

  void drawToWindow(const World& world, const RenderOptions& options);
  SDL_Surface* capture(const World& world, const RenderOptions& options, int width, int height);
  const char* driver() const;
  const Lighting& lighting() const { return scene_->lighting; }
  double movingMs() const { return frame_ ? movingMs_ / double(frame_) : 0; }  // per frame, to build what moves
  int viewsLastFrame() const { return views_; }

 private:
  struct Rect { float x0{-1}, y0{-1}, x1{1}, y1{1}; };  // NDC
  struct View {
    M4 view, viewProj;
    V3 eye;
    int sector{}, level{};
    int fromRip{-1};  // the rip this view looks out of, which it must not draw
    bool flipped{};
    Rect bounds;
  };
  enum Pass { kOpaque, kMaskPush, kDepthReset, kMaskPop, kMirrorBlend, kFireBlend, kShadow, kShadowDone, kPassCount };

  void release();
  void createResources(const World& world, LightOptions light);
  SDL_GPUShader* shader(SDL_GPUShaderStage stage, const uint32_t* spirv, size_t bytes, const char* msl,
                        int samplers, int uniforms);
  // kPrototype: the 1995 map as it was, which has its own textures and light.
  enum Surface { kNew, kPrototype, kClouds };
  SDL_GPUGraphicsPipeline* worldPipeline(Pass pass, bool flipped, Surface surface);
  SDL_GPUGraphicsPipeline* postPipeline(SDL_GPUTextureFormat format);
  void upload(SDL_GPUCommandBuffer* cmd, SDL_GPUBuffer* buffer, const void* data, uint32_t size, bool cycle);
  void ensureTargets(int width, int height);
  void renderFrame(SDL_GPUCommandBuffer* cmd, const World& world, const RenderOptions& options,
                   SDL_GPUTexture* output, SDL_GPUGraphicsPipeline* post, int width, int height);

  void drawView(const World& world, const View& view);
  void drawThrough(const World& world, const View& outer, const View& inner, SDL_GPUBuffer* buffer, Range mask);
  void buildMovingParts(const World& world);
  void draw95(const View& view, Range range, bool sky);
  void drawSky(const View& view, const Sky& sky, float time);
  void draw(Pass pass, const View& view, SDL_GPUBuffer* buffer, Range range, float alpha = 1, float brightness = 1);
  // Light on small things that hardly move, looked up again only when they have.
  struct Lit { V3 at; std::vector<Lighting::Glow> glows; V3 soft; uint64_t used{}; };
  const Lit& litAt(uint32_t id, int sector, V3 at, V3 up);
  void setScissor(const Rect& r);
  static bool projectBounds(const View& view, const V3 (&corners)[4], Rect& out);

  SDL_Window* window_{};
  SDL_GPUDevice* device_{};
  SDL_GPUTextureFormat depthFormat_{};
  SDL_GPUGraphicsPipeline *pipelines_[kPassCount][2]{}, *pipelines95_[2]{}, *sky98_{};
  SDL_GPUGraphicsPipeline *windowPost_{}, *capturePost_{};
  SDL_GPUSampler *textureSampler_{}, *texelSampler_{}, *sceneSampler_{}, *lightSampler_{};
  SDL_GPUTexture *textures_{}, *lightMap_{}, *textures95_{}, *light95_{}, *colors95_{}, *color_{}, *depth_{}, *smooth_{};  // smooth_: several samples a pixel, or none
  SDL_GPUBuffer *staticVertices_{}, *movingVertices_{};
  std::optional<SceneGeometry> scene_;
  Model guardModel_, playerModel_, handModel_, blasterModel_, beastModel_, wrenchModel_, crowbarModel_;
  std::vector<Model> itemModels_, corpseModels_, peopleModels_;  // per item, per body
  int sky95_{};
  int sector95_{-1};  // the room that is the 1995 map
  float fullSize95_{};  // depth to which its full-size textures are used
  // Rebuilt every frame.
  struct Body {
    int sector{};
    V3 eye;
    Range range;
  };
  std::vector<Vertex> moving_;
  std::vector<Range> creatures_, rims_, mines_, guards_;
  std::vector<Body> sparks_, chunks_, fires_, glows_;
  std::vector<Range> doors_, decals_, items_, stations_;
  Range text_, textBack_, gunFire_;
  struct Shadow { int sector{}; Range range; float strength{}; };
  std::vector<Shadow> shadows_;
  struct Glint { int sector{}; V3 at; float radius{}; V3 color; };  // a moving light
  std::vector<Glint> glints_;
  bool rich_{true}, plainLight_{};
  SDL_GPUSampleCount samples_{SDL_GPU_SAMPLECOUNT_1};
  std::unordered_map<uint32_t, Lit> lit_;
  uint64_t frame_{};
  std::vector<float> gas_;  // per room, as in the World
  std::vector<V3> ups_;     // per room
  float dark_{}, bob_{1}, hint_{};
  std::string hintWords_;
  std::optional<RenderOptions::Menu> menu_;
  V3 seen(const Player& p) const { return p.viewEye() + p.up() * (p.bob() * bob_); }
  int skySector_{-1};
  V3 haze_;                 // what the distance fades to outdoors
  int eyeSector_{};
  double movingMs_{};
  bool scene98_{};          // a scene is running: seen by a camera, not by the player
  bool flat_{};             // drawing text rather than the room
  struct Flash { int sector{-1}; V3 at; float radius{1}; V3 color; } flash_;
  V3 watcher_;
  float screenAspect_{1};
  Range gun_;
  bool showGun_{};
  std::vector<Range> ripMasks_;
  std::vector<Body> bodies_;
  uint32_t movingCapacity_{};
  int targetWidth_{}, targetHeight_{};

  SDL_GPUCommandBuffer* cmd_{};
  SDL_GPURenderPass* pass_{};
  M4 projection_;
  int maxDepth_{}, views_{};
};

}  // namespace prey
