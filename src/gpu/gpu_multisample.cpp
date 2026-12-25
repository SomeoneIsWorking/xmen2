/* gpu_multisample.cpp -- see gpu_multisample.h. */
#include "gpu_multisample.h"

#ifdef X2_WITH_SDL
#include "../native/x2_log.h"
#include "gpu_internal.h"
#include "gpu_pipeline.h"

#include <atomic>
#include <initializer_list>

namespace x2::gpu {
namespace {

constexpr SDL_GPUTextureFormat kSceneFormat =
    SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;

/* The options menu writes it; the frame reads it. */
constexpr unsigned kEverySample = 0x100u;
std::atomic<unsigned> g_configured{0u};
unsigned g_samples;
bool g_every_sample;

SDL_GPUTexture *g_color, *g_depth;
uint32_t g_width, g_height;

SDL_GPUSampleCount sdl_count(unsigned samples) {
  switch (samples) {
  case 2:
    return SDL_GPU_SAMPLECOUNT_2;
  case 4:
    return SDL_GPU_SAMPLECOUNT_4;
  case 8:
    return SDL_GPU_SAMPLECOUNT_8;
  default:
    return SDL_GPU_SAMPLECOUNT_1;
  }
}

bool supported(unsigned samples) {
  const SDL_GPUTextureFormat depth = gpu_depth_format();
  const SDL_GPUSampleCount count = sdl_count(samples);
  return SDL_GPUTextureSupportsSampleCount(g_gpu, kSceneFormat, count) &&
         (depth == SDL_GPU_TEXTUREFORMAT_INVALID ||
          SDL_GPUTextureSupportsSampleCount(g_gpu, depth, count));
}

void release_targets() {
  for (SDL_GPUTexture **target : {&g_color, &g_depth}) {
    if (*target != nullptr) {
      SDL_ReleaseGPUTexture(g_gpu, *target);
      *target = nullptr;
    }
  }
  g_width = 0;
  g_height = 0;
}

SDL_GPUTexture *make_target(SDL_GPUTextureFormat format,
                            SDL_GPUTextureUsageFlags usage) {
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = usage;
  info.width = g_width;
  info.height = g_height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = sdl_count(g_samples);
  return SDL_CreateGPUTexture(g_gpu, &info);
}

bool targets_ready(uint32_t width, uint32_t height) {
  if (g_color != nullptr && g_width == width && g_height == height) {
    return true;
  }
  release_targets();
  g_width = width;
  g_height = height;
  const SDL_GPUTextureFormat depth = gpu_depth_format();
  g_color = make_target(kSceneFormat, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
  if (g_color != nullptr && depth != SDL_GPU_TEXTUREFORMAT_INVALID) {
    g_depth = make_target(depth, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
  }
  if (g_color == nullptr ||
      (g_depth == nullptr && depth != SDL_GPU_TEXTUREFORMAT_INVALID)) {
    x2_log_error("gpu: the %ux%u targets for %ux anti-aliasing could not be "
                 "made: %s. Anti-aliasing is off from the next frame.\n",
                 width, height, g_samples, SDL_GetError());
    release_targets();
    return false;
  }
  return true;
}

} // namespace

unsigned gpu_multisample_supported(unsigned wanted) {
  if (g_gpu == nullptr) {
    return wanted;
  }
  for (const unsigned samples : {8u, 4u, 2u}) {
    if (samples <= wanted && supported(samples)) {
      return samples;
    }
  }
  return 0;
}

void gpu_multisample_configure(unsigned samples, bool every_sample) {
  g_configured = samples | (every_sample ? kEverySample : 0u);
}

void gpu_multisample_frame_begin(void) {
  static unsigned s_seen;
  const unsigned configured = g_configured;
  if (configured == s_seen) {
    return;
  }
  s_seen = configured;
  const unsigned samples =
      gpu_multisample_supported(configured & ~kEverySample);
  const bool every_sample = samples != 0 && (configured & kEverySample) != 0 &&
                            gpu_multisample_every_sample_offered();
  if (samples == g_samples && every_sample == g_every_sample) {
    return;
  }
  release_targets();
  gpu_pipelines_drop();
  g_samples = samples;
  g_every_sample = every_sample;
  x2_log_info("gpu: the scene is drawn with %u sample(s) a pixel%s\n",
              gpu_multisample_per_pixel(),
              every_sample ? ", each coloured by itself" : "");
}

SDL_GPUSampleCount gpu_multisample_count(void) { return sdl_count(g_samples); }

uint32_t gpu_multisample_per_pixel(void) {
  return g_samples != 0 ? g_samples : 1u;
}

bool gpu_multisample_every_sample() { return g_every_sample; }

int gpu_multisample_attach(SDL_GPUColorTargetInfo *color,
                           SDL_GPUDepthStencilTargetInfo *depth, uint32_t width,
                           uint32_t height) {
  if (g_samples == 0) {
    return 1;
  }
  if (!targets_ready(width, height)) {
    gpu_multisample_configure(0, false);
    return 0;
  }
  color->resolve_texture = color->texture;
  color->texture = g_color;
  /* Stored as well: a clear in the middle of the frame opens the pass again
     over what was drawn. */
  color->store_op = SDL_GPU_STOREOP_RESOLVE_AND_STORE;
  depth->texture = g_depth;
  return 1;
}

void gpu_multisample_shutdown(void) {
  if (g_gpu != nullptr) {
    release_targets();
  }
}

} // namespace x2::gpu

#else

namespace x2::gpu {
unsigned gpu_multisample_supported(unsigned wanted) { return wanted; }
void gpu_multisample_configure(unsigned, bool) {}
} // namespace x2::gpu

#endif
