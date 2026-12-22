#include "renderer.hpp"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>

#include "shaders/generated.hpp"

namespace prey {
namespace {

constexpr SDL_GPUTextureFormat kColorFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
constexpr float kNear = 0.02f, kFar = 200.0f, kFovY = 1.22f;
constexpr float kFog[4] = {0.015f, 0.03f, 0.035f, 1};
constexpr float kFogStart = 8, kFogEnd = 46;

template <class T>
T* need(T* p, const char* what) {
  if (!p) throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
  return p;
}
void need(bool ok, const char* what) {
  if (!ok) throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

struct CameraUniform { M4 viewProj, view; };
struct SurfaceUniform { float fog[4], params[4], rich[4], lightAt[4][4], lightColor[4][4]; };

}  // namespace

Renderer::Renderer(SDL_Window* window, const World& world, LightOptions light) : window_(window) {
  try {
    createResources(world, light);
  } catch (...) {
    release();
    throw;
  }
}

Renderer::~Renderer() { release(); }

void Renderer::release() {
  if (!device_) return;
  SDL_WaitForGPUIdle(device_);
  for (auto& pair : pipelines_)
    for (auto* p : pair) SDL_ReleaseGPUGraphicsPipeline(device_, p);
  for (auto* p : {pipelines95_[0], pipelines95_[1], sky98_}) SDL_ReleaseGPUGraphicsPipeline(device_, p);
  SDL_ReleaseGPUGraphicsPipeline(device_, windowPost_);
  SDL_ReleaseGPUGraphicsPipeline(device_, capturePost_);
  SDL_ReleaseGPUSampler(device_, textureSampler_);
  SDL_ReleaseGPUSampler(device_, texelSampler_);
  SDL_ReleaseGPUSampler(device_, sceneSampler_);
  SDL_ReleaseGPUSampler(device_, lightSampler_);
  for (auto* t : {textures_, lightMap_, textures95_, light95_, colors95_, color_, depth_, smooth_}) SDL_ReleaseGPUTexture(device_, t);
  for (auto* b : {staticVertices_, movingVertices_}) SDL_ReleaseGPUBuffer(device_, b);
  if (window_) SDL_ReleaseWindowFromGPUDevice(device_, window_);
  SDL_DestroyGPUDevice(device_);
  device_ = nullptr;
}

const char* Renderer::driver() const { return SDL_GetGPUDeviceDriver(device_); }

SDL_GPUShader* Renderer::shader(SDL_GPUShaderStage stage, const uint32_t* spirv, size_t bytes, const char* msl,
                                int samplers, int uniforms) {
  SDL_GPUShaderCreateInfo info{};
  if (SDL_GetGPUShaderFormats(device_) & SDL_GPU_SHADERFORMAT_SPIRV) {
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.code = reinterpret_cast<const Uint8*>(spirv);
    info.code_size = bytes;
    info.entrypoint = "main";
  } else {
    info.format = SDL_GPU_SHADERFORMAT_MSL;
    info.code = reinterpret_cast<const Uint8*>(msl);
    info.code_size = std::strlen(msl);
    info.entrypoint = "main0";
  }
  info.stage = stage;
  info.num_samplers = Uint32(samplers);
  info.num_uniform_buffers = Uint32(uniforms);
  return need(SDL_CreateGPUShader(device_, &info), "create shader");
}

SDL_GPUGraphicsPipeline* Renderer::worldPipeline(Pass pass, bool flipped, Surface surface) {
  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = shader(SDL_GPU_SHADERSTAGE_VERTEX, shaders::world_vert_spv, sizeof shaders::world_vert_spv,
                              shaders::world_vert_msl, 0, 1);
  info.fragment_shader = surface == kClouds
      ? shader(SDL_GPU_SHADERSTAGE_FRAGMENT, shaders::sky98_frag_spv, sizeof shaders::sky98_frag_spv, shaders::sky98_frag_msl, 0, 1)
      : surface == kPrototype
      ? shader(SDL_GPU_SHADERSTAGE_FRAGMENT, shaders::proto95_frag_spv, sizeof shaders::proto95_frag_spv,
               shaders::proto95_frag_msl, 3, 1)
      : shader(SDL_GPU_SHADERSTAGE_FRAGMENT, shaders::world_frag_spv, sizeof shaders::world_frag_spv,
               shaders::world_frag_msl, 2, 1);
  SDL_GPUVertexBufferDescription buffer{};
  buffer.pitch = sizeof(Vertex);
  SDL_GPUVertexAttribute attributes[4]{};
  for (Uint32 i = 0; i < 3; ++i) attributes[i] = {i, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, i * 12};
  attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 36};
  info.vertex_input_state = {&buffer, 1, attributes, 4};
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.cull_mode = pass == kDepthReset || pass == kFireBlend || pass == kShadow || pass == kShadowDone ? SDL_GPU_CULLMODE_NONE : SDL_GPU_CULLMODE_BACK;
  // A mirrored view reverses screen-space winding.
  info.rasterizer_state.front_face = flipped ? SDL_GPU_FRONTFACE_CLOCKWISE : SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
  info.rasterizer_state.enable_depth_clip = true;

  bool rewriteDepth = pass == kDepthReset || pass == kMaskPop;
  auto& ds = info.depth_stencil_state;
  ds.enable_depth_test = true;
  ds.enable_depth_write = pass == kOpaque || rewriteDepth;
  ds.compare_op = rewriteDepth ? SDL_GPU_COMPAREOP_ALWAYS : SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  ds.enable_stencil_test = true;
  ds.compare_mask = ds.write_mask = 0xff;
  SDL_GPUStencilOp op = pass == kMaskPush || pass == kShadow ? SDL_GPU_STENCILOP_INCREMENT_AND_CLAMP
                        : pass == kMaskPop || pass == kShadowDone ? SDL_GPU_STENCILOP_DECREMENT_AND_CLAMP
                                           : SDL_GPU_STENCILOP_KEEP;
  ds.front_stencil_state = {SDL_GPU_STENCILOP_KEEP, op, SDL_GPU_STENCILOP_KEEP, SDL_GPU_COMPAREOP_EQUAL};
  ds.back_stencil_state = ds.front_stencil_state;

  SDL_GPUColorTargetDescription color{};
  color.format = kColorFormat;
  color.blend_state.enable_color_write_mask = true;  // mask 0 = depth/stencil only
  if (pass == kOpaque || pass == kMirrorBlend || pass == kFireBlend || pass == kShadow) color.blend_state.color_write_mask = 0xf;
  if (pass == kMirrorBlend || pass == kFireBlend || pass == kShadow) {
    color.blend_state.enable_blend = true;
    color.blend_state.src_color_blendfactor = pass == kFireBlend ? SDL_GPU_BLENDFACTOR_ONE : SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    color.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  }
  info.target_info.color_target_descriptions = &color;
  info.target_info.num_color_targets = 1;
  info.target_info.depth_stencil_format = depthFormat_;
  info.target_info.has_depth_stencil_target = true;
  info.multisample_state.sample_count = samples_;
  auto* p = SDL_CreateGPUGraphicsPipeline(device_, &info);
  SDL_ReleaseGPUShader(device_, info.vertex_shader);
  SDL_ReleaseGPUShader(device_, info.fragment_shader);
  return need(p, "create world pipeline");
}

SDL_GPUGraphicsPipeline* Renderer::postPipeline(SDL_GPUTextureFormat format) {
  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = shader(SDL_GPU_SHADERSTAGE_VERTEX, shaders::post_vert_spv, sizeof shaders::post_vert_spv,
                              shaders::post_vert_msl, 0, 0);
  info.fragment_shader = shader(SDL_GPU_SHADERSTAGE_FRAGMENT, shaders::post_frag_spv, sizeof shaders::post_frag_spv,
                                shaders::post_frag_msl, 1, 1);
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  SDL_GPUColorTargetDescription color{};
  color.format = format;
  info.target_info.color_target_descriptions = &color;
  info.target_info.num_color_targets = 1;
  auto* p = SDL_CreateGPUGraphicsPipeline(device_, &info);
  SDL_ReleaseGPUShader(device_, info.vertex_shader);
  SDL_ReleaseGPUShader(device_, info.fragment_shader);
  return need(p, "create post pipeline");
}

void Renderer::createResources(const World& world, LightOptions light) {
  const Prototype95* proto = world.map.prototype.get();
  sector95_ = world.map.prototypeSector;
  if (proto) {
    sky95_ = proto->skyTexture;
    fullSize95_ = 2 * 64 * 159.8f / proto->units;
  }
  // DXIL is deliberately not requested: there is no DXIL bytecode in the tree
  // yet, so on Windows SDL picks its Vulkan driver instead of D3D12.
  device_ = need(SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV | SDL_GPU_SHADERFORMAT_MSL,
                                     SDL_getenv("PREY_GPU_DEBUG") != nullptr, nullptr), "create GPU device");
  if (window_ && !SDL_ClaimWindowForGPUDevice(device_, window_)) {
    window_ = nullptr;
    need(false, "claim window");
  }
  depthFormat_ = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
  if (!SDL_GPUTextureSupportsFormat(device_, depthFormat_, SDL_GPU_TEXTURETYPE_2D,
                                    SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
    depthFormat_ = SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;

  // Smooth edges, except in the exact copy of the 1995 game.
  if (!world.map.exact95 && SDL_GPUTextureSupportsSampleCount(device_, kColorFormat, SDL_GPU_SAMPLECOUNT_4) &&
      SDL_GPUTextureSupportsSampleCount(device_, depthFormat_, SDL_GPU_SAMPLECOUNT_4))
    samples_ = SDL_GPU_SAMPLECOUNT_4;
  for (int p = 0; p < kPassCount; ++p)
    for (int f = 0; f < 2; ++f) pipelines_[p][f] = worldPipeline(Pass(p), f, kNew);
  if (proto)
    for (int f = 0; f < 2; ++f) pipelines95_[f] = worldPipeline(kOpaque, f, kPrototype);
  if (world.map.sky.sector >= 0) sky98_ = worldPipeline(kOpaque, false, kClouds);
  capturePost_ = postPipeline(kColorFormat);
  if (window_) windowPost_ = postPipeline(SDL_GetGPUSwapchainTextureFormat(device_, window_));

  SDL_GPUSamplerCreateInfo sampler{};
  sampler.max_lod = 16;
  texelSampler_ = need(SDL_CreateGPUSampler(device_, &sampler), "create sampler");  // palette indices cannot be blended
  sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
  sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
  if (!world.map.exact95) {
    sampler.enable_anisotropy = true;  // floors stay sharp into the distance
    sampler.max_anisotropy = 8;
  }
  textureSampler_ = need(SDL_CreateGPUSampler(device_, &sampler), "create sampler");
  sampler.enable_anisotropy = false;
  sampler.max_anisotropy = 0;
  sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
  sampler.max_lod = 0;
  sampler.address_mode_u = sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  lightSampler_ = need(SDL_CreateGPUSampler(device_, &sampler), "create sampler");
  sampler = {};
  sceneSampler_ = need(SDL_CreateGPUSampler(device_, &sampler), "create sampler");

  scene_.emplace(buildScene(world.map, light));
  for (const Sector& s : world.map.sectors) ups_.push_back(s.up);
  if (!world.map.exact95) {
    const std::string folder = world.map.models + "/";
    guardModel_ = loadModel(folder + "guard.p98model");
    playerModel_ = loadModel(folder + "player.p98model");
    handModel_ = loadModel(folder + "hand.p98model");
    blasterModel_ = loadModel(folder + "blaster.p98model");
    if (std::any_of(world.map.guards.begin(), world.map.guards.end(), [](const GuardSpawn& g) { return g.beast; })) beastModel_ = loadModel(folder + "beast.p98model");
    wrenchModel_ = loadModel(folder + "wrench.p98model");
    crowbarModel_ = loadModel(folder + "crowbar.p98model");
    for (const Corpse& c : world.map.corpses) corpseModels_.push_back(loadModel(folder + c.model + ".p98model"));
    for (const PersonSpawn& p : world.map.people) peopleModels_.push_back(loadModel(folder + p.model + ".p98model"));
    for (const Item& t : world.map.items) itemModels_.push_back(loadModel(folder + t.model + ".p98model"));
  }
  SDL_GPUBufferCreateInfo buffer{};
  buffer.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  buffer.size = uint32_t(scene_->vertices.size() * sizeof(Vertex));
  staticVertices_ = need(SDL_CreateGPUBuffer(device_, &buffer), "create vertex buffer");

  int levels = 1;
  while ((kTextureSize >> levels) > 0) ++levels;
  SDL_GPUTextureCreateInfo texture{};
  texture.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;
  texture.format = kColorFormat;
  texture.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;  // target: for mipmaps
  texture.width = texture.height = kTextureSize;
  texture.layer_count_or_depth = Uint32(scene_->textures.size());
  texture.num_levels = Uint32(levels);
  textures_ = need(SDL_CreateGPUTexture(device_, &texture), "create texture array");
  constexpr int kSize95 = Prototype95::kTextureSize;
  int levels95 = 1;
  while ((kSize95 >> levels95) > 0) ++levels95;
  if (proto) {
    texture.width = texture.height = kSize95;
    texture.num_levels = Uint32(levels95);
    texture.layer_count_or_depth = Uint32(proto->textures.size());
    textures95_ = need(SDL_CreateGPUTexture(device_, &texture), "create 1995 textures");
  }

  const Lighting& baked = scene_->lighting;
  texture.type = SDL_GPU_TEXTURETYPE_2D;
  texture.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  texture.width = Uint32(baked.width());
  texture.height = Uint32(baked.height());
  texture.layer_count_or_depth = texture.num_levels = 1;
  lightMap_ = need(SDL_CreateGPUTexture(device_, &texture), "create light map");
  if (proto) {
    texture.width = Uint32(Prototype95::kLightWidth);
    texture.height = Uint32(proto->lightHeight);
    light95_ = need(SDL_CreateGPUTexture(device_, &texture), "create 1995 light map");
    texture.width = 256;
    texture.height = 32;
    colors95_ = need(SDL_CreateGPUTexture(device_, &texture), "create colour table");
  }

  auto* cmd = need(SDL_AcquireGPUCommandBuffer(device_), "acquire command buffer");
  upload(cmd, staticVertices_, scene_->vertices.data(), uint32_t(scene_->vertices.size() * sizeof(Vertex)), false);
  // Everything to copy, then one buffer and one copy pass for all of it.
  struct Picture { SDL_GPUTexture* to; Uint32 layer, level, w, h; std::vector<uint8_t> rgba; };
  std::vector<Picture> pictures;
  if (proto) {
    for (size_t i = 0; i < proto->textures.size(); ++i)
      for (size_t level = 0; level < size_t(levels95); ++level) {
        std::vector<uint8_t> rgba;
        for (uint8_t index : proto->textures[i][level]) rgba.insert(rgba.end(), {index, index, index, 255});
        pictures.push_back({textures95_, Uint32(i), Uint32(level), Uint32(kSize95 >> level), Uint32(kSize95 >> level), std::move(rgba)});
      }
    pictures.push_back({light95_, 0, 0, Uint32(Prototype95::kLightWidth), Uint32(proto->lightHeight), proto->light});
    pictures.push_back({colors95_, 0, 0, 256, 32, proto->colors});
  }
  for (size_t i = 0; i < scene_->textures.size(); ++i) pictures.push_back({textures_, Uint32(i), 0, kTextureSize, kTextureSize, std::move(scene_->textures[i])});
  scene_->textures.clear();
  pictures.push_back({lightMap_, 0, 0, Uint32(baked.width()), Uint32(baked.height()), baked.pixels()});
  uint32_t bytes = 0;
  for (const Picture& p : pictures) bytes += uint32_t(p.rgba.size());
  SDL_GPUTransferBufferCreateInfo staging{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes, 0};
  auto* transfer = need(SDL_CreateGPUTransferBuffer(device_, &staging), "create transfer buffer");
  auto* mapped = static_cast<uint8_t*>(need(SDL_MapGPUTransferBuffer(device_, transfer, false), "map transfer buffer"));
  for (const Picture& p : pictures) mapped = std::copy(p.rgba.begin(), p.rgba.end(), mapped);
  SDL_UnmapGPUTransferBuffer(device_, transfer);
  auto* copy = SDL_BeginGPUCopyPass(cmd);
  uint32_t offset = 0;
  for (const Picture& p : pictures) {
    SDL_GPUTextureTransferInfo from{transfer, offset, 0, 0};
    SDL_GPUTextureRegion to{};
    to.texture = p.to;
    to.layer = p.layer;
    to.mip_level = p.level;
    to.w = p.w;
    to.h = p.h;
    to.d = 1;
    SDL_UploadToGPUTexture(copy, &from, &to, false);
    offset += uint32_t(p.rgba.size());
  }
  SDL_EndGPUCopyPass(copy);
  SDL_ReleaseGPUTransferBuffer(device_, transfer);
  SDL_GenerateMipmapsForGPUTexture(cmd, textures_);  // the 1995 textures bring their own
  need(SDL_SubmitGPUCommandBuffer(cmd), "submit uploads");
}

void Renderer::upload(SDL_GPUCommandBuffer* cmd, SDL_GPUBuffer* buffer, const void* data, uint32_t size, bool cycle) {
  SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
  auto* transfer = need(SDL_CreateGPUTransferBuffer(device_, &info), "create transfer buffer");
  std::memcpy(need(SDL_MapGPUTransferBuffer(device_, transfer, false), "map transfer buffer"), data, size);
  SDL_UnmapGPUTransferBuffer(device_, transfer);
  auto* copy = SDL_BeginGPUCopyPass(cmd);
  SDL_GPUTransferBufferLocation from{transfer, 0};
  SDL_GPUBufferRegion to{buffer, 0, size};
  SDL_UploadToGPUBuffer(copy, &from, &to, cycle);
  SDL_EndGPUCopyPass(copy);
  SDL_ReleaseGPUTransferBuffer(device_, transfer);  // freed once the GPU is done with it
}

void Renderer::ensureTargets(int width, int height) {
  if (color_ && width == targetWidth_ && height == targetHeight_) return;
  SDL_ReleaseGPUTexture(device_, color_);
  SDL_ReleaseGPUTexture(device_, depth_);
  SDL_ReleaseGPUTexture(device_, smooth_);
  color_ = depth_ = smooth_ = nullptr;
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = kColorFormat;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = Uint32(width);
  info.height = Uint32(height);
  info.layer_count_or_depth = info.num_levels = 1;
  color_ = need(SDL_CreateGPUTexture(device_, &info), "create color target");
  info.sample_count = samples_;
  if (samples_ != SDL_GPU_SAMPLECOUNT_1) {
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    smooth_ = need(SDL_CreateGPUTexture(device_, &info), "create smooth color target");
  }
  info.format = depthFormat_;
  info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
  depth_ = need(SDL_CreateGPUTexture(device_, &info), "create depth target");
  targetWidth_ = width;
  targetHeight_ = height;
}

void Renderer::setScissor(const Rect& r) {
  int x0 = std::clamp(int(std::floor((r.x0 * .5f + .5f) * float(targetWidth_))), 0, targetWidth_);
  int x1 = std::clamp(int(std::ceil((r.x1 * .5f + .5f) * float(targetWidth_))), x0, targetWidth_);
  int y0 = std::clamp(int(std::floor((.5f - r.y1 * .5f) * float(targetHeight_))), 0, targetHeight_);
  int y1 = std::clamp(int(std::ceil((.5f - r.y0 * .5f) * float(targetHeight_))), y0, targetHeight_);
  SDL_Rect rect{x0, y0, x1 - x0, y1 - y0};
  SDL_SetGPUScissor(pass_, &rect);
}

// Intersects `out` with the screen bounds of a planar quad. False if nothing is visible.
bool Renderer::projectBounds(const View& view, const V3 (&corners)[4], Rect& out) {
  // View-space z >= kNear, tested with the rigid view matrix because viewProj may be oblique.
  Rect box{1e9f, 1e9f, -1e9f, -1e9f};
  auto add = [&](V3 world) {
    V4 c = transform(view.viewProj, {world.x, world.y, world.z, 1});
    float w = std::max(c.w, 1e-6f);
    box = {std::min(box.x0, c.x / w), std::min(box.y0, c.y / w), std::max(box.x1, c.x / w), std::max(box.y1, c.y / w)};
  };
  for (int i = 0; i < 4; ++i) {
    V3 a = corners[i], b = corners[(i + 1) % 4];
    float za = point(view.view, a).z - kNear, zb = point(view.view, b).z - kNear;
    if (za >= 0) add(a);
    if ((za >= 0) != (zb >= 0)) add(a + (b - a) * (za / (za - zb)));
  }
  out = {std::max(out.x0, box.x0), std::max(out.y0, box.y0), std::min(out.x1, box.x1), std::min(out.y1, box.y1)};
  return out.x0 < out.x1 && out.y0 < out.y1;
}

void Renderer::draw(Pass pass, const View& view, SDL_GPUBuffer* buffer, Range range, float alpha, float brightness) {
  if (!range.count) return;
  SDL_BindGPUGraphicsPipeline(pass_, pipelines_[pass][view.flipped]);
  SDL_GPUBufferBinding vertices{buffer, 0};
  SDL_BindGPUVertexBuffers(pass_, 0, &vertices, 1);
  SDL_GPUTextureSamplerBinding textures[2]{{textures_, textureSampler_}, {lightMap_, lightSampler_}};
  SDL_BindGPUFragmentSamplers(pass_, 0, textures, 2);
  SDL_SetGPUStencilReference(pass_, Uint8(view.level));
  CameraUniform camera{view.viewProj, view.view};
  SDL_PushGPUVertexUniformData(cmd_, 0, &camera, sizeof camera);
  bool clear = view.sector == sector95_ || pass == kFireBlend;  // no fog in the 1995 map
  SurfaceUniform surface{{kFog[0], kFog[1], kFog[2], 1}, {clear ? 1e6f : kFogStart, clear ? 2e6f : kFogEnd, alpha, brightness}, {}, {}, {}};
  for (auto& l : surface.lightAt) l[2] = 1e9f, l[3] = 1;
  if (!clear && skySector_ >= 0 && view.sector == skySector_) {  // outdoors: far, and into the sky at the horizon
    surface.params[0] = 14;
    surface.params[1] = 120;
    for (int i = 0; i < 3; ++i) surface.fog[i] = haze_[i];
  }
  if (!clear) {
    if (float level = view.sector >= 0 && size_t(view.sector) < gas_.size() ? gas_[size_t(view.sector)] : 0; level > 0 && !flat_) {
      const float thick = level, color[3] = {.17f, .25f, .06f}, thin = 1 - thick;
      surface.params[0] = kFogStart * thin * thin;
      surface.params[1] = 4.2f + (kFogEnd - 4.2f) * thin * thin * thin;
      for (int i = 0; i < 3; ++i) surface.fog[i] += (color[i] - surface.fog[i]) * std::min(thick * 5, 1.0f);
    }
    if (dark_ > 0 && !flat_) {  // the same fog, black and right before the eyes
      const float f = std::min(dark_, .999f);
      surface.params[0] = std::min(surface.params[0], -f / (1 - f) * surface.params[1]);
      for (int i = 0; i < 3; ++i) surface.fog[i] *= 1 - f;
    }
  } else if (dark_ > .4f && !flat_) {
    return;
  }
  if (pass != kFireBlend && !flat_) {
    int n = 0;
    for (const Glint& g : glints_) {  // the most important ones come first
      if (g.sector != view.sector || n == 4 || plainLight_) continue;
      V3 at = point(view.view, g.at);
      for (int i = 0; i < 3; ++i) surface.lightAt[n][i] = at[i], surface.lightColor[n][i] = g.color[i];
      surface.lightAt[n++][3] = g.radius;
    }
    if (rich_ && !plainLight_ && pass != kShadow && view.sector >= 0) {
      V3 up = direction(view.view, ups_[size_t(view.sector)]);
      surface.rich[0] = 1;
      for (int i = 0; i < 3; ++i) surface.rich[i + 1] = up[i];
    }
  }
  SDL_PushGPUFragmentUniformData(cmd_, 0, &surface, sizeof surface);
  SDL_DrawGPUPrimitives(pass_, range.count, 1, range.first, 0);
}

// The 1995 map, or its sky, which goes first and fills the view.
void Renderer::draw95(const View& view, Range range, bool sky) {
  SDL_BindGPUGraphicsPipeline(pass_, pipelines95_[!sky && view.flipped]);
  SDL_GPUBufferBinding vertices{staticVertices_, 0};
  SDL_BindGPUVertexBuffers(pass_, 0, &vertices, 1);
  SDL_GPUTextureSamplerBinding textures[3]{{textures95_, texelSampler_}, {light95_, texelSampler_}, {colors95_, texelSampler_}};
  SDL_BindGPUFragmentSamplers(pass_, 0, textures, 3);
  SDL_SetGPUStencilReference(pass_, Uint8(view.level));
  CameraUniform camera{sky ? M4{} : view.viewProj, view.view};
  SDL_PushGPUVertexUniformData(cmd_, 0, &camera, sizeof camera);
  const M4& v = view.view;  // its rows are the view's right, up and forward
  float surface[5][4] = {{v.at(0, 0), v.at(0, 1), v.at(0, 2), 0}, {-v.at(1, 0), -v.at(1, 1), -v.at(1, 2), 0},
                         {v.at(2, 0), v.at(2, 1), v.at(2, 2), 0},
                         {float(targetWidth_), float(targetHeight_), float(sky95_), sky ? 1.0f : 0.0f},
                         {160 * projection_.at(0, 0), fullSize95_, 0, 0}};
  SDL_PushGPUFragmentUniformData(cmd_, 0, surface, sizeof surface);
  SDL_DrawGPUPrimitives(pass_, range.count, 1, range.first, 0);
}

void Renderer::drawSky(const View& view, const Sky& sky, float time) {
  SDL_BindGPUGraphicsPipeline(pass_, sky98_);
  SDL_GPUBufferBinding vertices{staticVertices_, 0};
  SDL_BindGPUVertexBuffers(pass_, 0, &vertices, 1);
  SDL_SetGPUStencilReference(pass_, Uint8(view.level));
  CameraUniform camera{M4{}, view.view};
  SDL_PushGPUVertexUniformData(cmd_, 0, &camera, sizeof camera);
  const M4& v = view.view;
  float surface[7][4] = {{v.at(0, 0), v.at(0, 1), v.at(0, 2), 0}, {-v.at(1, 0), -v.at(1, 1), -v.at(1, 2), 0},
                         {v.at(2, 0), v.at(2, 1), v.at(2, 2), 0},
                         {float(targetWidth_), float(targetHeight_), projection_.at(0, 0), time},
                         {sky.high.x, sky.high.y, sky.high.z, 0}, {sky.low.x, sky.low.y, sky.low.z, 0},
                         {sky.cloud.x, sky.cloud.y, sky.cloud.z, 0}};
  SDL_PushGPUFragmentUniformData(cmd_, 0, surface, sizeof surface);
  SDL_DrawGPUPrimitives(pass_, scene_->fullscreen.count, 1, scene_->fullscreen.first, 0);
}

// Draws `inner` inside the pixels of `mask`, then seals the hole: afterwards
// stencil is back at the outer level and depth holds the mask surface.
void Renderer::drawThrough(const World& world, const View& outer, const View& inner, SDL_GPUBuffer* buffer, Range mask) {
  setScissor(inner.bounds);
  draw(kMaskPush, outer, buffer, mask);
  View reset;
  reset.level = inner.level;
  draw(kDepthReset, reset, staticVertices_, scene_->fullscreen);
  drawView(world, inner);
  setScissor(inner.bounds);
  View seal = outer;
  seal.level = inner.level;
  draw(kMaskPop, seal, buffer, mask);
  setScissor(outer.bounds);
}

void Renderer::drawView(const World& world, const View& view) {
  ++views_;
  const Map& map = world.map;
  setScissor(view.bounds);
  if (view.sector == map.sky.sector) drawSky(view, map.sky, world.time);
  if (view.sector == sector95_ && !map.relit) {
    if (view.sector != map.sky.sector) draw95(view, scene_->fullscreen, true);
    draw95(view, scene_->rooms[size_t(view.sector)], false);
  } else {
    draw(kOpaque, view, staticVertices_, scene_->rooms[view.sector]);
  }
  auto worn = [&](int wall) { return 0.55f + 0.45f * float(world.wallHealth[size_t(wall)]) / float(map.walls[size_t(wall)].health); };
  for (size_t i = 0; i < map.walls.size(); ++i)
    if (map.walls[i].sector == view.sector && world.wallHealth[i] > 0) draw(kOpaque, view, staticVertices_, scene_->walls[i], 1, worn(int(i)));
  for (size_t i = 0; i < map.props.size(); ++i) {
    const Prop& p = map.props[i];
    if (p.sector == view.sector && (p.wall < 0 || world.wallHealth[size_t(p.wall)] > 0)) draw(kOpaque, view, staticVertices_, scene_->props[i], 1, p.wall < 0 ? 1 : worn(p.wall));
  }
  for (size_t i = 0; i < map.doors.size(); ++i)
    if (map.doors[i].sector == view.sector) draw(kOpaque, view, movingVertices_, doors_[i]);
  for (size_t i = 0; i < map.items.size(); ++i)
    if (map.items[i].sector == view.sector && !world.itemTaken[i]) draw(kOpaque, view, movingVertices_, items_[i]);
  for (size_t i = 0; i < map.stations.size(); ++i)
    if (map.stations[i].sector == view.sector) draw(kOpaque, view, movingVertices_, stations_[i]);
  for (const Body& b : chunks_)
    if (b.sector == view.sector) draw(kOpaque, view, movingVertices_, b.range);
  for (size_t i = 0; i < world.decals.size(); ++i)
    if (world.decals[i].sector == view.sector) draw(kMirrorBlend, view, movingVertices_, decals_[i], world.decals[i].kind == Decal::kScorch ? .72f : .9f);
  for (const Shadow& b : shadows_)
    if (b.sector == view.sector) {
      draw(kShadow, view, movingVertices_, b.range, b.strength);
      View counted = view;
      ++counted.level;
      draw(kShadowDone, counted, movingVertices_, b.range);
    }
  for (size_t i = 0; i < map.creatures.size(); ++i)
    if (map.creatures[i].sector == view.sector) draw(kOpaque, view, movingVertices_, creatures_[i]);
  for (size_t i = 0; i < world.mines.size(); ++i)
    if (world.mines[i].sector == view.sector) draw(kOpaque, view, movingVertices_, mines_[i]);
  for (size_t i = 0; i < world.rips.size(); ++i)
    // From behind there is no portal to see, though rings are things and stay.
    if (world.rips[i].sector == view.sector && (world.rips[i].rings || int(i) == view.fromRip || world.rips[i].faces(view.eye))) draw(kOpaque, view, movingVertices_, rims_[i]);
  for (size_t i = 0; i < world.guards.size(); ++i)
    if (world.guards[i].sector == view.sector) draw(kOpaque, view, movingVertices_, guards_[i]);
  for (const Body& b : sparks_)
    if (b.sector == view.sector) draw(kOpaque, view, movingVertices_, b.range);
  // Nobody sees their own body straight on, nor from inside a copy of it.
  for (const Body& b : bodies_)
    if ((view.level > 0 || scene98_) && b.sector == view.sector && length(b.eye - view.eye) > 0.3f) draw(kOpaque, view, movingVertices_, b.range);

  // Clips everything on the near side of a plane given in the inner room's space.
  auto finish = [&](View& inner, V3 n, V3 onPlane) {
    inner.level = view.level + 1;
    V3 vn = direction(inner.view, n);
    inner.viewProj = obliqueNear(projection_, {vn.x, vn.y, vn.z, -dot(vn, point(inner.view, onPlane))}) * inner.view;
  };

  if (view.level < maxDepth_) {
    for (size_t i = 0; i < map.portals.size(); ++i) {
      const Portal& p = map.portals[i];
      float behind = dot(p.frame.center - view.eye, p.frame.normal);
      if (p.from != view.sector || behind <= 0) continue;
      View inner;
      inner.bounds = view.bounds;
      V3 r = p.frame.right * p.half, u = p.frame.up * p.half, c = p.frame.center;
      // Within reach of the near plane the projected quad understates the opening.
      if (behind > 0.15f && !projectBounds(view, {c - r - u, c + r - u, c + r + u, c - r + u}, inner.bounds)) continue;
      const Portal& exit = map.portals[p.link];
      inner.sector = p.to;
      inner.flipped = view.flipped;
      inner.eye = point(p.through, view.eye);
      inner.view = view.view * exit.through;  // exit.through is the inverse of p.through
      finish(inner, -exit.frame.normal, exit.frame.center);
      drawThrough(world, view, inner, staticVertices_, scene_->portalMasks[i]);
    }
    for (size_t i = 0; i < world.rips.size(); ++i) {
      const Rip& p = world.rips[i];
      float ahead = dot(p.frame.center - view.eye, p.frame.normal);
      if (p.sector != view.sector || int(i) == view.fromRip || ahead <= 0) continue;
      View inner;
      inner.bounds = view.bounds;
      V3 r = p.frame.right * p.half, u = p.frame.up * p.half, c = p.frame.center;
      if (std::abs(ahead) > 0.15f && !projectBounds(view, {c - r - u, c + r - u, c + r + u, c - r + u}, inner.bounds)) continue;
      const Rip& exit = world.rips[size_t(p.link)];
      inner.sector = exit.sector;
      inner.fromRip = p.link;
      inner.flipped = view.flipped;
      inner.eye = point(p.through, view.eye);
      inner.view = view.view * exit.through;
      finish(inner, -exit.frame.normal, exit.frame.center);
      drawThrough(world, view, inner, movingVertices_, ripMasks_[i]);
    }
  }
  for (size_t i = 0; i < map.mirrors.size(); ++i) {
    const MirrorFloor& m = map.mirrors[i];
    const Box& b = m.area;
    if (m.sector != view.sector || view.eye.z <= b.min.z) continue;
    View inner;
    inner.bounds = view.bounds;
    float z = b.min.z, alpha = 1;
    if (view.level < maxDepth_) {
      if (!projectBounds(view, {b.min, {b.max.x, b.min.y, z}, {b.max.x, b.max.y, z}, {b.min.x, b.max.y, z}}, inner.bounds))
        continue;
      M4 reflect = mirrorZ(z);
      inner.sector = view.sector;
      inner.flipped = !view.flipped;
      inner.eye = point(reflect, view.eye);
      inner.view = view.view * reflect;
      finish(inner, {0, 0, 1}, b.min);
      drawThrough(world, view, inner, staticVertices_, scene_->mirrorFloors[i]);
      alpha = 1 - m.reflectivity;
    }
    // Past the recursion limit the floor is simply opaque.
    draw(kMirrorBlend, view, staticVertices_, scene_->mirrorFloors[i], alpha);
  }
  for (const Body& b : fires_)
    if (b.sector == view.sector) draw(kFireBlend, view, movingVertices_, b.range, -1);
  for (const Body& b : glows_)
    if (b.sector == view.sector) draw(kFireBlend, view, movingVertices_, b.range, -2);
}

const Renderer::Lit& Renderer::litAt(uint32_t id, int sector, V3 at, V3 up) {
  Lit& l = lit_[id];
  if (l.used == 0 || length(l.at - at) > 0.6f) {
    const Lighting& light = scene_->lighting;
    l.at = at;
    l.glows = light.probe(sector, at);
    l.soft = light.ambient(sector) + light.bouncedBelow(sector, at, -up);
  }
  l.used = frame_;
  return l;
}

void Renderer::buildMovingParts(const World& world) {
  const Lighting& light = scene_->lighting;
  moving_.clear();
  creatures_.clear();
  rims_.clear();
  mines_.clear();
  ripMasks_.clear();
  bodies_.clear();
  guards_.clear();
  sparks_.clear();
  chunks_.clear();
  fires_.clear();
  glows_.clear();
  doors_.clear();
  decals_.clear();
  ++frame_;
  auto record = [&](auto&& emit) {
    Range r{uint32_t(moving_.size()), 0};
    emit();
    r.count = uint32_t(moving_.size()) - r.first;
    return r;
  };
  for (const auto& c : world.map.creatures) creatures_.push_back(record([&] { appendCreature(moving_, light, c, world.time); }));
  for (const Mine& m : world.mines)
    mines_.push_back(record([&] { appendMine(moving_, m.position, world.map.sectors[size_t(m.sector)].up, m.armed, world.time); }));
  for (const Rip& p : world.rips) {
    rims_.push_back(record([&] {
      if (p.rings) appendRings(moving_, light, p.sector, p.frame, p.half, world.time);
      else appendRim(moving_, p.frame, p.half);
    }));
    ripMasks_.push_back(record([&] { appendPortalMask(moving_, p.frame, p.half, p.rings); }));
  }
  const size_t looks = world.map.materials.size();
  items_.clear();
  stations_.clear();
  auto standing = [&](V3 foot, float yaw, int sector) {
    M4 turn;
    turn.at(0, 0) = turn.at(1, 1) = std::cos(yaw);
    turn.at(1, 0) = std::sin(yaw);
    turn.at(0, 1) = -std::sin(yaw);
    M4 place = standingFrame(world.map.sectors[size_t(sector)].up) * turn;
    for (int k = 0; k < 3; ++k) place.at(k, 3) = foot[k];
    return place;
  };
  for (size_t i = 0; i < world.map.items.size(); ++i) {
    const Item& t = world.map.items[i];
    V3 up = world.map.sectors[size_t(t.sector)].up;
    const Lit& l = litAt(0x90000000u + uint32_t(i), t.sector, t.foot + up * .3f, up);
    // A slow gleam, so that it is not overlooked.
    float gleam = .10f + .22f * std::pow(std::max(0.0f, std::sin(world.time * 2.4f)), 6.0f);
    Bones bones;
    bones[kRoot] = standing(t.foot, t.yaw, t.sector);
    items_.push_back(record([&] { if (!world.itemTaken[i]) appendModel(moving_, itemModels_[i], bones, {l.glows, l.soft + V3{gleam, gleam, gleam}, watcher_}); }));
  }
  for (size_t i = 0; i < world.map.corpses.size(); ++i) {
    const Corpse& c = world.map.corpses[i];
    V3 up = world.map.sectors[size_t(c.sector)].up;
    const Lit& l = litAt(0xb0000000u + uint32_t(i), c.sector, c.feet + up * .5f, up);
    Pose lying;
    lying.fallen = 1;
    chunks_.push_back({c.sector, c.feet, record([&] { appendModel(moving_, corpseModels_[i], poseBones(lying, standing(c.feet, c.yaw, c.sector)), {l.glows, l.soft * 1.4f, watcher_, rich_ && length(c.feet - watcher_) < 9}); })});
  }
  for (size_t i = 0; i < world.map.stations.size(); ++i) {
    const HealthStation& s = world.map.stations[i];
    V3 up = world.map.sectors[size_t(s.sector)].up;
    const Lit& l = litAt(0xa0000000u + uint32_t(i), s.sector, s.position + s.out * .4f, up);
    M4 place;  // x out of the wall
    V3 y = cross(up, s.out), axes[3] = {s.out, y, up};
    for (int a = 0; a < 3; ++a) {
      for (int k = 0; k < 3; ++k) place.at(a, k) = axes[k][a];
      place.at(a, 3) = s.position[a];
    }
    float left = world.stationCharge[i] / kStationCharge;
    Look shell{kArmor, {.75f, .77f, .8f}, {}, 2, 2}, dark{kMetal, {.16f, .17f, .19f}, {}, 2, 2}, red{kGlow, V3{1.5f, .16f, .12f} * (left > 0 ? 1.0f : .15f), {}, 1, 1}, green{kGlow, {.25f, 1.5f, .45f}, {}, 1, 1};
    stations_.push_back(record([&] {
      appendBox(moving_, {{0, -.20f, -.28f}, {.12f, .20f, .28f}}, place, shell, l.glows, l.soft);
      appendBox(moving_, {{.12f, -.15f, -.24f}, {.125f, -.05f, .06f}}, place, dark, l.glows, l.soft);
      const std::vector<Lighting::Glow> none;
      const V3 lit{1, 1, 1};
      if (left > 0) appendBox(moving_, {{.12f, -.14f, -.23f}, {.13f, -.06f, -.23f + .28f * left}}, place, green, none, lit * .6f);
      appendBox(moving_, {{.12f, .035f, -.02f}, {.128f, .085f, .18f}}, place, red, none, lit * .6f);  // a cross
      appendBox(moving_, {{.12f, -.04f, .055f}, {.128f, .16f, .105f}}, place, red, none, lit * .6f);
    }));
  }
  for (size_t i = 0; i < world.map.doors.size(); ++i) {
    const Door& d = world.map.doors[i];
    float a = world.doorAngle(int(i));
    M4 place;  // turns about the hinge
    place.at(0, 0) = place.at(1, 1) = std::cos(a);
    place.at(1, 0) = std::sin(a);
    place.at(0, 1) = -std::sin(a);
    V3 back = direction(place, d.hinge);
    for (int k = 0; k < 3; ++k) place.at(k, 3) = d.hinge[k] - back[k];
    // Lit as seen from half a metre in front of either side, whichever gets more light.
    V3 middle = (d.box.min + d.box.max) * 0.5f, thin = d.box.max.x - d.box.min.x < d.box.max.y - d.box.min.y ? V3{.5f, 0, 0} : V3{0, .5f, 0};
    const Lit &one = litAt(0x80000000u + uint32_t(i) * 2, d.sector, point(place, middle + thin), {0, 0, 1}), &two = litAt(0x80000001u + uint32_t(i) * 2, d.sector, point(place, middle - thin), {0, 0, 1});
    std::vector<Lighting::Glow> glows = one.glows;
    for (const auto& l : two.glows)
      if (std::none_of(glows.begin(), glows.end(), [&](const auto& o) { return length(o.position - l.position) < 1e-3f; })) glows.push_back(l);
    doors_.push_back(record([&] { appendBox(moving_, d.box, place, scene_->looks[looks + world.map.walls.size() + i], glows, (one.soft + two.soft) * .5f); }));
  }
  for (const Chunk& c : world.chunks) {
    V3 up = world.map.sectors[size_t(c.sector)].up;
    const Lit& l = litAt(c.id, c.sector, c.position + up * .12f, up);
    M4 place = c.turn;
    float left = std::clamp((20 - (world.time - c.born)) / 2, 0.0f, 1.0f), high = std::min({c.size.x, c.size.y, c.size.z}) * .5f;
    V3 at = c.position + up * high, half = c.size * (.5f * left);
    for (int i = 0; i < 3; ++i) place.at(i, 3) = at[i];
    chunks_.push_back({c.sector, at, record([&] { appendBox(moving_, {-half, half}, place, scene_->looks[looks + size_t(c.wall)], l.glows, l.soft); })});
  }
  for (const Decal& d : world.decals) {
    const Lit& l = litAt(d.id, d.sector, d.center + d.normal * .15f, world.map.sectors[size_t(d.sector)].up);
    decals_.push_back(record([&] { appendDecal(moving_, d, l.soft + Lighting::shine(l.glows, d.center, d.normal)); }));
  }
  std::erase_if(lit_, [&](const auto& l) { return l.second.used + 120 < frame_; });
  flash_ = {};
  shadows_.clear();
  glints_.clear();
  // `range`: what has just been recorded there.
  auto shadow = [&](int sector, Range range, V3 foot) {
    if (!rich_ || !range.count || length(foot - watcher_) > 24) return;
    const V3 up = world.map.sectors[size_t(sector)].up;
    // From the light that counts most here.
    float weight = .08f;
    V3 from = (foot + up * 4) * weight;
    for (const Lighting::Glow& g : light.probe(sector, foot + up)) {
      float reach = std::max(1 - length(g.position - foot) / std::max(g.radius, .1f), 0.0f), w = (g.color.x + g.color.y + g.color.z) * reach * reach;
      if (dot(g.position - foot, up) < 1.2f) continue;
      from = from + g.position * w;
      weight += w;
    }
    Range r = record([&] { appendShadow(moving_, range, foot, up, from * (1 / weight)); });
    shadows_.push_back({sector, r, .30f + .22f * std::min(weight, 1.0f)});
  };
  for (const Fire& f : world.map.fires) {
    V3 up = world.map.sectors[size_t(f.sector)].up;
    fires_.push_back({f.sector, f.foot, record([&] { appendFlames(moving_, f.foot, up, f.size, watcher_, world.time); })});
  }
  for (const Blast& b : world.blasts) {
    float t = world.time - b.at;
    fires_.push_back({b.sector, b.position, record([&] { appendBlast(moving_, b, world.map.sectors[size_t(b.sector)].up, watcher_, t); })});
    float bright = 1.1f * std::exp(-t * 4.0f);
    if (bright > .02f && (flash_.sector < 0 || bright > flash_.color.x)) flash_ = {b.sector, b.position + world.map.sectors[size_t(b.sector)].up * .5f, b.radius * 2.4f, V3{1, .55f, .24f} * bright};
  }

  const V3 watcher = seen(world.player);
  // Nobody needs to be built who is more than two doorways away.
  std::vector<int> away(world.map.sectors.size(), world.rips.empty() ? 9 : 0);
  away[size_t(eyeSector_)] = away[size_t(world.player.sector)] = 0;
  for (int hop = 0; hop < 2; ++hop)
    for (const Portal& q : world.map.portals) away[size_t(q.to)] = std::min(away[size_t(q.to)], away[size_t(q.from)] + 1);
  auto unseen = [&](int sector) { return away[size_t(sector)] > 2; };
  // A person of either kind, with a weapon in hand if `armed`.
  auto person = [&](const Model& model, int sector, const M4& place, const Pose& pose, float flash) {
    Shine shine{light.probe(sector, point(place, {0, 0, 1.2f})), light.ambient(sector) + light.bouncedBelow(sector, point(place, {0, 0, 1}), -direction(place, {0, 0, 1})), watcher};
    shine.soft = shine.soft * 1.7f + V3{.025f, .025f, .025f} + V3{.7f, .2f, .12f} * flash;
    shine.fine = rich_ && length(point(place, {0, 0, 1}) - watcher_) < 7 && (&model != &playerModel_ || scene98_);  // oneself is only a shadow
    Bones bones = poseBones(pose, place);
    appendModel(moving_, model, bones, shine);
    if (pose.armed) {
      Bones gun;
      gun[kRoot] = bones[kWeapon];
      appendModel(moving_, blasterModel_, gun, shine);
    }
    return bones;
  };
  for (const Guard& g : world.guards) {
    if (!guards_.empty()) shadow(world.guards[guards_.size() - 1].sector, guards_.back(), world.guards[guards_.size() - 1].feet);
    Pose p;
    if (!g.present || unseen(g.sector)) {
      guards_.push_back({});
      continue;
    }
    if (g.beast) {
      p.walked = g.walked;
      p.stride = std::min(length(g.velocity) / 2.2f, 1.0f);
      p.breath = world.time + float(guards_.size()) * 1.7f;
      p.ready = g.charge >= 0 ? g.charge : 0;
      float bit = world.time - (g.nextShot - 1.0f);
      p.hurt = g.charge < 0 && bit > -.2f && bit < .25f ? 1 - std::abs(bit) * 4 : 0;
      p.aimPitch = g.state == Guard::kAlert ? 1 : g.state == Guard::kPain ? .8f : 0;
      p.fallen = g.state == Guard::kDead ? 1 : g.state == Guard::kDying ? std::min((world.time - g.since) / 0.8f, 1.0f) : 0;
      M4 place = world.guardPlace(g);
      Shine shine{light.probe(g.sector, point(place, {0, 0, 1.3f})), light.ambient(g.sector) + light.bouncedBelow(g.sector, point(place, {0, 0, 1}), -direction(place, {0, 0, 1})), watcher};
      shine.soft = shine.soft * 1.6f + V3{.03f, .03f, .035f} + V3{.7f, .2f, .12f} * std::max(0.0f, 1 - (world.time - g.hurtAt) * 5);
      shine.fine = rich_ && length(point(place, {0, 0, 1}) - watcher_) < 9;
      guards_.push_back(record([&] { appendModel(moving_, beastModel_, poseBeast(p, place), shine); }));
      continue;
    }
    p.armed = true;
    p.walked = g.walked;
    p.stride = std::min(length(g.velocity) / 1.5f, 1.0f);
    p.breath = world.time + float(guards_.size()) * 1.3f;
    p.ready = g.state == Guard::kStasis ? 0 : g.state == Guard::kAlert ? std::min((world.time - g.since) / 0.3f, 1.0f) : g.state == Guard::kSeek ? 0.55f : 1.0f;
    p.fallen = g.state == Guard::kDead ? 1 : g.state == Guard::kDying ? std::min((world.time - g.since) / 0.8f, 1.0f) : 0;
    p.hurt = std::max(0.0f, 1 - (world.time - g.hurtAt) * 3.5f);
    V3 up = world.map.sectors[size_t(g.sector)].up, to = g.aim - (g.feet + up * 1.35f);
    if (g.state != Guard::kStasis) p.aimPitch = std::clamp(std::asin(std::clamp(dot(normalize(to), up), -1.0f, 1.0f)), -.8f, .8f);
    M4 place = world.guardPlace(g);
    guards_.push_back(record([&] {
      Bones b = person(guardModel_, g.sector, place, p, std::max(0.0f, 1 - (world.time - g.hurtAt) * 5));
      if (g.charge >= 0) appendSpark(moving_, point(b[kWeapon], blasterModel_.at("muzzle_a")), 0.03f + 0.09f * g.charge, V3{.4f, 1, .5f} * (0.5f + g.charge));
    }));
  }
  if (!guards_.empty()) shadow(world.guards.back().sector, guards_.back(), world.guards.back().feet);
  for (size_t i = 0; i < world.people.size(); ++i) {
    const Person& who = world.people[i];
    if (who.state == Person::kWaits || who.state == Person::kGone) continue;
    const int sector = world.map.people[i].sector;
    if (unseen(sector)) continue;
    const V3 up = world.map.sectors[size_t(sector)].up;
    const float t = world.time - who.since;
    Pose p;
    p.walked = who.walked;
    p.stride = who.state == Person::kRuns ? 1 : 0;
    p.breath = world.time + float(i) * 1.1f;
    p.fallen = who.state == Person::kFallen ? std::min(t / 0.8f, 1.0f) : 0;
    if (world.map.people[i].model == "guard") p.armed = who.state != Person::kFallen, p.ready = p.stride > 0 ? .2f : 1;
    V3 feet = who.feet;
    if (who.state == Person::kTaken) {
      float rise = std::max(t - .7f, 0.0f);
      feet = feet + up * (.35f * std::min(t, .7f) + .80f * rise * rise);
      p.hurt = std::min(t, 1.0f) * .7f;  // head back, arms loose
      fires_.push_back({sector, who.feet, record([&] { appendBeam(moving_, who.feet, up, t, kTakenTime, watcher); })});
      flash_ = {sector, who.feet + up * 1.6f, 11, V3{.35f, 1.2f, .7f} * std::clamp(std::min(t * 2, (kTakenTime - t) * 2), 0.0f, 1.0f)};
    }
    M4 turn;
    turn.at(0, 0) = turn.at(1, 1) = std::cos(who.yaw);
    turn.at(1, 0) = std::sin(who.yaw);
    turn.at(0, 1) = -turn.at(1, 0);
    M4 place = standingFrame(up) * turn;
    for (int k = 0; k < 3; ++k) place.at(k, 3) = feet[k];
    if (world.map.people[i].thing) {
      const Lit& l = litAt(0xc0000000u + uint32_t(i), sector, feet, up);
      Bones whole;
      // It leans into its way, and never hangs quite still.
      M4 lean;
      const std::string& kind = world.map.people[i].model;
      const bool flies = kind == "shuttle", floats = flies || kind.starts_with("keeper");
      const float roll = floats ? .03f * std::sin(world.time * .9f) : 0, sway = flies ? .10f * std::sin(world.time * 1.3f) : floats ? .04f * std::sin(world.time * 1.7f) : 0;
      lean.at(1, 1) = lean.at(2, 2) = std::cos(roll);
      lean.at(1, 2) = -std::sin(roll);
      lean.at(2, 1) = std::sin(roll);
      whole[kRoot] = place * lean;
      whole[kRoot].at(2, 3) += sway;
      const V3 cold{.30f, 1.05f, .85f};
      chunks_.push_back({sector, feet, record([&] { appendModel(moving_, peopleModels_[i], whole, {l.glows, l.soft * 1.3f + V3{.05f, .07f, .07f} * (flies ? 1.0f : .4f), watcher_, !flies && rich_}); })});
      if (kind == "cigarette") glows_.push_back({sector, feet, record([&] { appendGlow(moving_, point(whole[kRoot], {.046f, 0, 0}), .030f, V3{1.4f, .45f, .10f} * (.7f + .3f * std::sin(world.time * 2.1f)), watcher_, 0); })});
      if (!flies) continue;
      glows_.push_back({sector, feet, record([&] {
        const float pulse = .8f + .2f * std::sin(world.time * 7);
        appendGlow(moving_, point(whole[kRoot], {0, 0, -1.0f}), 2.6f, cold * (.42f * pulse), watcher_, world.time * .3f);
        for (float side : {-1.0f, 1.0f}) {
          V3 jet = point(whole[kRoot], {-4.3f, side * 2.7f, .1f});
          appendGlow(moving_, jet, 1.0f, V3{1.0f, .55f, .22f} * (.6f * pulse), watcher_, side);
          appendGlow(moving_, jet, .4f, V3{1.3f, 1.1f, .8f} * pulse, watcher_, side);
        }
      })});
      if (rich_) glints_.insert(glints_.begin(), {sector, feet - up * 1.5f, 15, cold * .55f});
      continue;
    }
    if (feet.z < world.map.sectors[size_t(sector)].box.max.z - 2) chunks_.push_back({sector, feet, record([&] {
      if (world.map.people[i].model != "beast") person(peopleModels_[i], sector, place, p, 0);
      else appendModel(moving_, beastModel_, poseBeast(p, place), {light.probe(sector, point(place, {0, 0, 1.3f})), light.ambient(sector) * 1.6f + V3{.03f, .03f, .035f}, watcher_, rich_});
    })});
    if (who.state != Person::kTaken && !chunks_.empty()) shadow(sector, chunks_.back().range, feet);
  }
  auto spark = [&](int sector, V3 at, float radius, V3 color) {
    if (!rich_) sparks_.push_back({sector, at, record([&] { appendSpark(moving_, at, radius, color); })});
    else fires_.push_back({sector, at, record([&] { appendGlow(moving_, at, radius * 2.6f, color * 1.1f, watcher_, 0); })});
  };
  for (const Bolt& b : world.bolts) {
    V3 along = normalize(b.velocity);
    V3 at = b.position + b.drawnOff * std::max(0.0f, 1 - (world.time - b.born) * 5);
    if (b.owner < 0 && world.time - b.born < 0.02f) continue;  // still inside the barrel
    if (b.nuke) {
      fires_.push_back({b.sector, at, record([&] {
        appendGlow(moving_, at, .5f, V3{1.3f, .75f, .3f}, watcher_, world.time * 9);
        for (int i = 1; i < 9; ++i) appendGlow(moving_, at - along * (.16f * float(i)), .34f - .03f * float(i), V3{.8f, .35f, .1f} * (1 - .11f * float(i)), watcher_, float(i));
      })});
      spark(b.sector, at, .09f, {1.6f, 1.4f, 1});
      if (flash_.sector < 0) flash_ = {b.sector, at, 5, {.9f, .5f, .2f}};
      continue;
    }
    V3 color = b.owner < 0 ? V3{.35f, .95f, 1.2f} : V3{.4f, 1, .5f};
    float size = b.owner < 0 ? 0.05f : 0.09f;
    if (rich_) {  // a drop of light with a tail, that lights the walls it passes
      const int links = 9;
      glows_.push_back({b.sector, at, record([&] {
        for (int i = 0; i < links; ++i) appendGlow(moving_, at - along * (size * 1.0f * float(i)), size * (1.5f - .13f * float(i)), color * (.55f * (1 - float(i) / links)), watcher_, 0);
        appendGlow(moving_, at, size * .8f, V3{1.1f, 1.2f, 1.2f}, watcher_, 0);
        appendGlow(moving_, at, size * 4.0f, color * .16f, watcher_, .5f);
      })});
      glints_.push_back({b.sector, at, 3.6f, color * .55f});
    } else for (int i = 0; i < 5; ++i) spark(b.sector, at - along * (size * (b.owner < 0 ? 1.6f : 0.9f) * float(i)), size * (1 - 0.18f * float(i)), color * (1 - 0.15f * float(i)));
  }
  for (const Impact& h : world.impacts) {
    float age = (world.time - h.at) / 0.25f;
    if (rich_ && !h.flesh) {  // chips fly and a little smoke hangs on
      const float t = world.time - h.at;
      const int seed = int(h.at * 977) + int(h.position.x * 31 + h.position.y * 17);
      fires_.push_back({h.sector, h.position, record([&] {
        M4 out = standingFrame(h.normal);
        for (int i = 0; i < 9; ++i) {
          auto rnd = [&](int k) { float s = std::sin(float(seed % 1000 + i * 57 + k * 131) * 12.9898f) * 43758.547f; return s - std::floor(s); };
          float turn = rnd(1) * 6.283f, wide = .4f + 1.6f * rnd(2);
          V3 way = direction(out, {std::cos(turn) * wide, std::sin(turn) * wide, 1.2f + 2.4f * rnd(3)});
          V3 chip = h.position + way * t - world.map.sectors[size_t(h.sector)].up * (4.9f * t * t);
          if (t < .25f) appendGlow(moving_, chip, .022f, (h.pulse ? V3{.5f, 1.1f, 1.3f} : V3{1.5f, 1, .45f}) * (1 - t * 3.6f), watcher_, 0);
        }
        for (int i = 0; i < 3; ++i) appendGlow(moving_, h.position + h.normal * (.05f + .5f * t + .05f * float(i)), .07f + .5f * t, V3{.10f, .10f, .105f} * std::max(1 - t * 3.6f, 0.0f), watcher_, float(i) * 2 + t);
      })});
      if (t < .09f) glints_.push_back({h.sector, h.position + h.normal * .2f, 2.2f, (h.pulse ? V3{.3f, .8f, .95f} : V3{.9f, .6f, .3f}) * (1 - t * 11)});
    }
    spark(h.sector, h.position + h.normal * (0.03f + 0.1f * age), 0.09f * (1 - age), h.flesh ? V3{1, .15f, .1f} : h.pulse ? V3{.5f, 1, 1.1f} : V3{1, .8f, .4f});
  }

  if (flash_.sector >= 0) glints_.insert(glints_.begin(), {flash_.sector, flash_.at, flash_.radius, flash_.color});
  if (scene98_) glints_.insert(glints_.begin(), {eyeSector_, watcher_, 6, {.34f, .30f, .26f}});  // on faces, as on a film set
  if (rich_) {
    const Player& me = world.player;
    // The shot lights up the room.
    if (float t = world.time - world.shotTime; showGun_ && me.weapon < Player::kWrench && t >= 0 && t < .07f)
      glints_.insert(glints_.begin(), {me.sector, watcher_ + me.forward() * .7f, 7, (me.weapon == Player::kBlaster ? V3{.25f, .75f, .9f} : V3{1.0f, .68f, .34f}) * (1 - t * 11)});
    for (const Fire& f : world.map.fires) {
      float t = world.time * 9 + float(f.sector) + f.foot.x, flicker = .55f + .25f * std::sin(t) + .2f * std::sin(t * 2.7f + 1);
      if (length(f.foot - watcher_) < 30) glints_.push_back({f.sector, f.foot + world.map.sectors[size_t(f.sector)].up * (f.size * .7f), f.size * 3 + 2, V3{.75f, .33f, .10f} * flicker});
    }
    for (const Strip& s : world.map.strips) {
      V3 to = watcher_ - (s.from + s.to) * .5f;
      float far = length(to), facing = dot(to, s.out) / std::max(far, .01f), strong = std::max({s.color.x, s.color.y, s.color.z});
      if (far > 26 || facing < .02f || strong <= 0) continue;
      float wide = length(s.to - s.from);
      int n = std::clamp(int(wide / .45f), 1, 7);
      V3 tone = s.color * (std::min(strong, 1.0f) / strong * .34f * std::min(facing * 3, 1.0f) * std::clamp((26 - far) / 8, 0.0f, 1.0f));
      glows_.push_back({s.sector, s.from, record([&] {
        for (int i = 0; i < n; ++i) appendCorona(moving_, s.from + (s.to - s.from) * ((float(i) + .5f) / float(n)) + s.out * .03f, .55f + s.width, tone, watcher_);
      })});
    }
  }

  text_ = textBack_ = {};
  const bool says = !world.message.empty() && world.time - world.messageAt < world.messageFor, hints = scene98_ && hint_ > 0;
  if ((showGun_ || scene98_) && (says || hints)) {
    float aspect = screenAspect_, high = .062f;
    // As many lines as it takes, broken between words.
    std::vector<std::string> lines(1);
    size_t most = size_t(1.7f / (high * (6 / 7.0f) / aspect));
    std::istringstream words(says ? world.message : "");
    for (std::string word; words >> word;) {
      if (!lines.back().empty() && lines.back().size() + 1 + word.size() > most) lines.emplace_back();
      lines.back() += (lines.back().empty() ? "" : " ") + word;
    }
    float fade = std::clamp((world.messageFor - (world.time - world.messageAt)) * 2, 0.0f, 1.0f), top = scene98_ ? -.56f : -.42f, wide = 0;
    for (const auto& l : lines) wide = std::max(wide, textWidth(l, high, aspect));
    if (says) textBack_ = record([&] {
      float x = wide / 2 + .04f, y1 = top + .04f, y0 = top - high * (1.5f * float(lines.size()) - .5f) - .04f;
      auto at = [&](float px, float py) { return Vertex{{px, py, 0}, {0, 0, float(kPlaster)}, {0, 0, 0}, Lighting::kFullyLit}; };
      for (const Vertex& v : {at(-x, y0), at(x, y0), at(x, y1), at(-x, y0), at(x, y1), at(-x, y1)}) moving_.push_back(v);
    });
    text_ = record([&] {
      if (hints) appendText(moving_, hintWords_, -textWidth(hintWords_, .045f, aspect) / 2, .64f, .045f, aspect, V3{.62f, .60f, .52f} * hint_);
      for (size_t i = 0; i < lines.size(); ++i) appendText(moving_, lines[i], -textWidth(lines[i], high, aspect) / 2, top - high * 1.5f * float(i), high, aspect, V3{1, .95f, .8f} * fade);
    });
  }

  if (menu_) {  // in place of whatever else was written
    const float aspect = screenAspect_, high = .066f, step = high * 1.75f, tall = step * float(menu_->lines.size() + 2);
    float wide = textWidth(menu_->title, high * 1.3f, aspect);
    for (const auto& l : menu_->lines) wide = std::max(wide, textWidth("> " + l + " <", high, aspect));
    textBack_ = record([&] {
      auto at = [&](float px, float py) { return Vertex{{px, py, 0}, {0, 0, float(kPlaster)}, {0, 0, 0}, Lighting::kFullyLit}; };
      const float x = wide / 2 + .10f, y = tall / 2 + .06f;
      for (int layer = 0; layer < 2; ++layer)
        for (const Vertex& v : {at(-x, -y), at(x, -y), at(x, y), at(-x, -y), at(x, y), at(-x, y)}) moving_.push_back(v);
    });
    text_ = record([&] {
      float top = tall / 2;
      appendText(moving_, menu_->title, -textWidth(menu_->title, high * 1.3f, aspect) / 2, top, high * 1.3f, aspect, {1.0f, .62f, .22f});
      top -= step * 2;
      for (size_t i = 0; i < menu_->lines.size(); ++i, top -= step) {
        const bool here = int(i) == menu_->at;
        const std::string l = here ? "> " + menu_->lines[i] + " <" : menu_->lines[i];
        appendText(moving_, l, -textWidth(l, high, aspect) / 2, top, high, aspect, here ? V3{1, .95f, .8f} : V3{.55f, .52f, .45f});
      }
    });
  }

  gun_ = gunFire_ = {};
  V3 muzzle, along;
  if (showGun_ && !world.playerDead() && world.player.weapon != Player::kNothing) gun_ = record([&] {
    const Player& p = world.player;
    HeldGun g;
    g.sector = p.sector;
    g.eye = seen(p);
    g.forward = p.forward();
    g.right = p.right();
    g.up = p.up();
    g.sinceShot = world.time - world.shotTime;
    if (world.reloading()) g.reload = std::clamp(1 - (p.readyAt - world.time) / kReloadTime, 0.0f, 1.0f);
    g.bob = p.walked;
    g.stride = p.bounce * bob_;
    g.turned = kCylinder - p.rounds;
    g.blaster = p.weapon == Player::kBlaster;
    g.melee = p.weapon == Player::kWrench;
    g.aim = p.aim * p.aim * (3 - 2 * p.aim);
    g.side = p.pulses % 2 ? 1.0f : -1.0f;
    g.raised = (world.time - p.switchedAt) / kSwitchTime;
    g.softFlash = rich_;
    M4 place = gunPlace(g);
    if (rich_ && !g.melee && g.sinceShot < .07f) {
      muzzle = point(place, g.blaster ? blasterModel_.at(g.side > 0 ? "muzzle_a" : "muzzle_b") + V3{.02f, 0, 0} : V3{.16f, 0, 0});
      along = direction(place, {1, 0, 0});
    }
    GunLight shine = gunLight(light, g);
    Bones hold;
    if (g.melee) {
      hold[kRoot] = place;
      appendModel(moving_, p.crowbar ? crowbarModel_ : wrenchModel_, hold, {shine.glows, shine.soft, g.eye, rich_});
    } else if (g.blaster) {
      hold[kRoot] = place;
      appendModel(moving_, blasterModel_, hold, {shine.glows, shine.soft, g.eye, rich_});
      if (g.sinceShot < 0.05f && !rich_) appendSpark(moving_, point(place, blasterModel_.at(g.side > 0 ? "muzzle_a" : "muzzle_b") + V3{.02f, 0, 0}), 0.03f * (1 - 0.6f * g.sinceShot / 0.05f), {.5f, 1.2f, 1.5f});
    } else {
      appendRevolver(moving_, g, place, shine);
      M4 grip;  // the revolver's grip leans back
      const float lean = .32f;
      grip.at(0, 0) = grip.at(2, 2) = std::cos(lean);
      grip.at(0, 2) = std::sin(lean);
      grip.at(2, 0) = -std::sin(lean);
      grip.at(0, 3) = -.068f;
      grip.at(2, 3) = -.062f;
      place = place * grip;
    }
    hold[kRoot] = place;
    M4 wrist;  // raised to the eye, the gun is held from below
    const float bend = (g.melee ? 0 : g.blaster ? .10f : .50f) * g.aim;
    wrist.at(0, 0) = wrist.at(2, 2) = std::cos(bend);
    wrist.at(0, 2) = -std::sin(bend);
    wrist.at(2, 0) = std::sin(bend);
    const V3 pivot{-.095f, -.013f, -.012f}, moved = pivot - direction(wrist, pivot);
    for (int i = 0; i < 3; ++i) wrist.at(i, 3) = moved[i];
    hold[kForearmR] = place * wrist;
    appendModel(moving_, handModel_, hold, {shine.glows, shine.soft, g.eye, rich_});
  });

  const Player& p = world.player;
  M4 place;
  if (length(along) > 0) gunFire_ = record([&] {
    const float t = (world.time - world.shotTime) / .07f, left = 1 - t;
    const V3 tone = world.player.weapon == Player::kBlaster ? V3{.3f, .95f, 1.2f} : V3{1.3f, .75f, .28f};
    const float turn = float(int(world.shotTime * 997) % 628) * .01f;
    for (int i = 0; i < 5; ++i) appendGlow(moving_, muzzle + along * (.022f * float(i) * (1 + t)), (.030f - .004f * float(i)) * (.7f + t), tone * (left * (.9f - .12f * float(i))), watcher_, turn + float(i));
    appendGlow(moving_, muzzle, .10f, tone * (.28f * left), watcher_, turn);
  });
  V3 axes[3] = {p.heading(), -p.right(), p.up()}, feet = p.viewEye() - p.up() * kEyeHeight;
  for (int i = 0; i < 3; ++i) {
    for (int k = 0; k < 3; ++k) place.at(i, k) = axes[k][i];
    place.at(i, 3) = feet[i];
  }
  float stride = std::min(length(p.velocity) / 1.5f, 1.0f);
  auto body = [&](int sector, const M4& at) {
    Pose pose;
    pose.armed = !world.playerDead() && p.weapon < Player::kWrench;
    pose.walked = p.walked;
    pose.stride = stride;
    pose.breath = world.time;
    pose.ready = p.weapon == Player::kNothing ? 0.1f : p.sprinting ? 0.2f : 1.0f;
    pose.aimPitch = std::clamp(p.pitch, -1.0f, 1.0f);
    pose.fallen = scene98_ && world.spared && p.health < 6 ? std::min((world.time - world.shot.start) / 0.8f, 1.0f) : world.playerDead() ? std::min((world.time - world.diedTime) / 0.8f, 1.0f) : 0;
    pose.hurt = std::max(0.0f, 1 - (world.time - world.hurtTime) * 3.5f) * .5f;
    Range r = record([&] { person(playerModel_, sector, at, pose, std::max(0.0f, 1 - (world.time - world.hurtTime) * 5)); });
    bodies_.push_back({sector, point(at, {0, 0, kEyeHeight}), r});
    if (p.grounded) shadow(sector, r, point(at, {0, 0, 0}));
  };
  body(p.sector, place);
  // Halfway through a portal the body is in both places.
  auto straddles = [&](const PortalFrame& f, float half) {
    V3 d = p.eye - f.center;
    return std::abs(dot(d, f.normal)) < 0.5f && std::abs(dot(d, f.right)) < half && std::abs(dot(d, f.up)) < half;
  };
  for (const Portal& q : world.map.portals)
    if (q.from == p.sector && straddles(q.frame, q.half)) body(q.to, q.through * place);
  for (const Rip& q : world.rips)
    if (q.sector == p.sector && straddles(q.frame, q.half)) body(world.rips[size_t(q.link)].sector, q.through * place);
}

void Renderer::renderFrame(SDL_GPUCommandBuffer* cmd, const World& world, const RenderOptions& given,
                           SDL_GPUTexture* output, SDL_GPUGraphicsPipeline* post, int width, int height) {
  RenderOptions options = given;
  int eyeSector = world.player.sector;
  if (scene98_ = world.inScene() && !given.camera; scene98_) {
    V3 eye, look;
    world.sceneCamera(eye, look, eyeSector);
    const V3 up = world.map.sectors[size_t(eyeSector)].up, forward = normalize(look - eye);
    options.camera = CameraPose{eye, forward, normalize(cross(forward, up))};
  }
  eyeSector_ = eyeSector;
  int h = options.internalHeight > 0 ? std::min(options.internalHeight, height) : height;
  int w = std::max(1, width * h / height);
  ensureTargets(w, h);

  gas_.clear();
  for (const Gas& g : world.gas) gas_.push_back(g.level);
  dark_ = world.dark();
  bob_ = options.bob;
  hint_ = options.menu ? 0 : options.skipHint;
  hintWords_ = options.skipWords;
  menu_ = options.menu;
  rich_ = options.rich && !world.map.exact95;
  skySector_ = world.map.sky.sector;
  haze_ = world.map.sky.low * .8f;
  watcher_ = options.camera ? options.camera->eye : seen(world.player);
  showGun_ = options.crosshair && !options.camera && !world.map.exact95;
  screenAspect_ = float(width) / float(height);
  const Uint64 began = SDL_GetTicksNS();
  buildMovingParts(world);
  movingMs_ += double(SDL_GetTicksNS() - began) * 1e-6;
  if (uint32_t size = uint32_t(moving_.size() * sizeof(Vertex))) {
    if (size > movingCapacity_) {
      SDL_ReleaseGPUBuffer(device_, movingVertices_);  // freed once the GPU is done with it
      movingVertices_ = nullptr;
      movingCapacity_ = size * 2;
      SDL_GPUBufferCreateInfo buffer{};
      buffer.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
      buffer.size = movingCapacity_;
      movingVertices_ = need(SDL_CreateGPUBuffer(device_, &buffer), "create moving vertex buffer");
    }
    upload(cmd, movingVertices_, moving_.data(), size, true);
  }

  SDL_GPUColorTargetInfo color{};
  color.texture = color_;
  if (world.map.exact95) color.clear_color = {0, 0, 0, 1};
  else color.clear_color = {kFog[0], kFog[1], kFog[2], 1};
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.store_op = SDL_GPU_STOREOP_STORE;
  color.cycle = true;
  if (smooth_) {
    color.texture = smooth_;
    color.resolve_texture = color_;
    color.store_op = SDL_GPU_STOREOP_RESOLVE;
    color.cycle_resolve_texture = true;
  }
  SDL_GPUDepthStencilTargetInfo depth{};
  depth.texture = depth_;
  depth.clear_depth = 1;
  depth.load_op = depth.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
  depth.store_op = depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  depth.cycle = true;
  cmd_ = cmd;
  pass_ = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
  maxDepth_ = std::clamp(options.portalDepth, 0, 8);
  views_ = 0;
  float aspect = float(width) / float(height);
  if (world.map.exact95) {
    // The program is 320 wide with a focal length of 159.8, and samples a pixel at its top left corner.
    projection_ = projection(2 * std::atan(160 / (159.8f * aspect)), aspect, kNear, kFar * 10);
    projection_.at(0, 2) = 1 / float(w);
    projection_.at(1, 2) = -1 / float(h);
  } else {
    const float raised = scene98_ ? 0 : world.player.aim * world.player.aim * (3 - 2 * world.player.aim);
    projection_ = projection(kFovY * (1 - (world.player.weapon == Player::kBlaster ? .30f : .24f) * raised), aspect, kNear, kFar);
  }
  View view;
  view.sector = eyeSector;
  CameraPose from = options.camera.value_or(CameraPose{seen(world.player), world.player.forward(), world.player.right()});
  view.eye = from.eye;
  view.view = viewMatrix(from.eye, from.forward, from.right);
  view.viewProj = projection_ * view.view;
  drawView(world, view);
  if (gun_.count) {  // on top of everything, so it never sinks into a wall
    setScissor(view.bounds);
    draw(kDepthReset, View{}, staticVertices_, scene_->fullscreen);
    plainLight_ = true;  // it has its own light already
    draw(kOpaque, view, movingVertices_, gun_);
    plainLight_ = false;
    draw(kFireBlend, view, movingVertices_, gunFire_, -2);
  }
  if (text_.count) {
    setScissor(view.bounds);
    draw(kDepthReset, View{}, staticVertices_, scene_->fullscreen);
    View flat;
    flat.view = flat.viewProj = M4{};
    flat_ = true;
    draw(kMirrorBlend, flat, movingVertices_, textBack_, .5f);
    draw(kFireBlend, flat, movingVertices_, text_, -1);
    flat_ = false;
  }
  SDL_EndGPURenderPass(pass_);

  SDL_GPUColorTargetInfo target{};
  target.texture = output;
  target.load_op = SDL_GPU_LOADOP_DONT_CARE;
  target.store_op = SDL_GPU_STOREOP_STORE;
  pass_ = SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);
  SDL_BindGPUGraphicsPipeline(pass_, post);
  SDL_GPUTextureSamplerBinding scene{color_, sceneSampler_};
  SDL_BindGPUFragmentSamplers(pass_, 0, &scene, 1);
  const Player& p = world.player;
  float health = std::clamp(p.health / kPlayerHealth, 0.0f, 1.0f);
  // The meter beats along with the sound of the heart.
  float crosshair = !options.crosshair || scene98_ || menu_ || world.playerDead() || world.darkAt >= 0 ? 0.0f
                    : world.time - world.hitTime > 0.25f     ? (p.aim > .6f && p.weapon == Player::kRevolver ? 0.0f : 1.0f)  // the sights do it then
                    : world.lastHitHead                      ? 3.0f
                                                             : 2.0f;
  float params[16] = {float(w), float(h), options.dither16 ? 1.0f : 0.0f, crosshair,
                      options.crosshair && !scene98_ && world.dark() < .3f ? health : -1.0f, float(p.rounds),
                      options.crosshair ? std::clamp(1 - (world.time - world.hurtTime) * 2.5f, 0.0f, 1.0f) : 0.0f,
                      options.crosshair && world.playerDead() ? std::clamp(world.time - world.diedTime, 0.0f, 1.0f) : 0.0f,
                      std::exp(-world.heart * 5) * (health > 0 ? 1.0f : 0.0f),
                      world.reloading() ? std::clamp(1 - (p.readyAt - world.time) / kReloadTime, 0.0f, 1.0f) : 0.0f,
                      p.weapon == Player::kBlaster ? p.battery : p.weapon == Player::kWrench || p.weapon == Player::kNothing ? 2.0f : -1.0f, world.time,
                      scene98_ ? 1.0f : 0.0f, 0, 0, 0};
  SDL_PushGPUFragmentUniformData(cmd, 0, params, sizeof params);
  SDL_DrawGPUPrimitives(pass_, 3, 1, 0, 0);
  SDL_EndGPURenderPass(pass_);
}

void Renderer::drawToWindow(const World& world, const RenderOptions& options) {
  auto* cmd = need(SDL_AcquireGPUCommandBuffer(device_), "acquire command buffer");
  SDL_GPUTexture* swapchain = nullptr;
  Uint32 w = 0, h = 0;
  bool acquired = SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window_, &swapchain, &w, &h);
  if (acquired && swapchain) renderFrame(cmd, world, options, swapchain, windowPost_, int(w), int(h));
  need(SDL_SubmitGPUCommandBuffer(cmd), "submit frame");
  if (!acquired || !swapchain) SDL_Delay(10);  // minimized
}

SDL_Surface* Renderer::capture(const World& world, const RenderOptions& options, int width, int height) {
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = kColorFormat;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
  info.width = Uint32(width);
  info.height = Uint32(height);
  info.layer_count_or_depth = info.num_levels = 1;
  auto* output = need(SDL_CreateGPUTexture(device_, &info), "create capture target");
  SDL_GPUTransferBufferCreateInfo staging{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, Uint32(width * height * 4), 0};
  auto* transfer = need(SDL_CreateGPUTransferBuffer(device_, &staging), "create download buffer");

  auto* cmd = need(SDL_AcquireGPUCommandBuffer(device_), "acquire command buffer");
  renderFrame(cmd, world, options, output, capturePost_, width, height);
  auto* copy = SDL_BeginGPUCopyPass(cmd);
  SDL_GPUTextureRegion from{};
  from.texture = output;
  from.w = Uint32(width);
  from.h = Uint32(height);
  from.d = 1;
  SDL_GPUTextureTransferInfo to{transfer, 0, 0, 0};
  SDL_DownloadFromGPUTexture(copy, &from, &to);
  SDL_EndGPUCopyPass(copy);
  auto* fence = need(SDL_SubmitGPUCommandBufferAndAcquireFence(cmd), "submit capture");
  need(SDL_WaitForGPUFences(device_, true, &fence, 1), "wait for capture");
  SDL_ReleaseGPUFence(device_, fence);

  auto* surface = need(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32), "create surface");
  auto* pixels = static_cast<const uint8_t*>(need(SDL_MapGPUTransferBuffer(device_, transfer, false), "map capture"));
  for (int y = 0; y < height; ++y)
    std::memcpy(static_cast<uint8_t*>(surface->pixels) + y * surface->pitch, pixels + y * width * 4, size_t(width) * 4);
  SDL_UnmapGPUTransferBuffer(device_, transfer);
  SDL_ReleaseGPUTransferBuffer(device_, transfer);
  SDL_ReleaseGPUTexture(device_, output);
  return surface;
}

}  // namespace prey
