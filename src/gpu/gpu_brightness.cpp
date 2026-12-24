/* gpu_brightness.cpp -- see gpu_brightness.h. */
#include "gpu_brightness.h"

#include <atomic>

namespace x2::gpu {
namespace {
/* The options menu writes it; the frame reads it. */
std::atomic<unsigned> g_percent{x2::config::kBrightnessDefault};
} // namespace

void gpu_brightness_configure(unsigned percent) { g_percent = percent; }
} // namespace x2::gpu

#ifdef X2_WITH_SDL
#include "../native/x2_log.h"
#include "gpu_internal.h"
#include "gpu_shader_data.h"

#include <cmath>
#include <cstddef>

namespace x2::gpu {
namespace {

const GpuShaderWord kVertexCode[] =
#include "shaders/brightness_vert.inc"
    ;
const GpuShaderWord kFragmentCode[] =
#include "shaders/brightness_frag.inc"
    ;

constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
/* The slider's ends halve and double the exponent. */
constexpr float kPercentToDouble = 50.0F;

struct Uniforms {
  float exponent;
  float pad[3];
};

SDL_GPUGraphicsPipeline *g_pipeline;
SDL_GPUSampler *g_sampler;
SDL_GPUTexture *g_result;
uint32_t g_width, g_height;
bool g_failed;

template <std::size_t Count>
SDL_GPUShader *shader(const GpuShaderWord (&code)[Count],
                      SDL_GPUShaderStage stage) {
  SDL_GPUShaderCreateInfo info{};
  info.code = reinterpret_cast<const Uint8 *>(code);
  info.code_size = X2_GPU_SHADER_SIZE(code);
  info.entrypoint = "main";
  info.format = X2_GPU_SHADER_FORMAT;
  info.stage = stage;
  if (stage == SDL_GPU_SHADERSTAGE_FRAGMENT) {
    info.num_samplers = 1;
    info.num_uniform_buffers = 1;
  }
  return SDL_CreateGPUShader(g_gpu, &info);
}

SDL_GPUGraphicsPipeline *make_pipeline() {
  SDL_GPUShader *vertex = shader(kVertexCode, SDL_GPU_SHADERSTAGE_VERTEX);
  SDL_GPUShader *fragment = shader(kFragmentCode, SDL_GPU_SHADERSTAGE_FRAGMENT);
  SDL_GPUGraphicsPipeline *pipeline = nullptr;
  if (vertex != nullptr && fragment != nullptr) {
    SDL_GPUColorTargetDescription target{};
    target.format = kFormat;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex;
    info.fragment_shader = fragment;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    pipeline = SDL_CreateGPUGraphicsPipeline(g_gpu, &info);
  }
  if (vertex != nullptr) {
    SDL_ReleaseGPUShader(g_gpu, vertex);
  }
  if (fragment != nullptr) {
    SDL_ReleaseGPUShader(g_gpu, fragment);
  }
  return pipeline;
}

bool result_ready(uint32_t width, uint32_t height) {
  if (g_result != nullptr && g_width == width && g_height == height) {
    return true;
  }
  if (g_result != nullptr) {
    SDL_ReleaseGPUTexture(g_gpu, g_result);
  }
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = kFormat;
  info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  g_result = SDL_CreateGPUTexture(g_gpu, &info);
  g_width = width;
  g_height = height;
  return g_result != nullptr;
}

bool ready(uint32_t width, uint32_t height) {
  if (g_failed) {
    return false;
  }
  if (g_pipeline == nullptr) {
    g_pipeline = make_pipeline();
  }
  if (g_sampler == nullptr) {
    const SDL_GPUSamplerCreateInfo info{};
    g_sampler = SDL_CreateGPUSampler(g_gpu, &info);
  }
  if (g_pipeline == nullptr || g_sampler == nullptr ||
      !result_ready(width, height)) {
    x2_log_error("gpu: the %ux%u brightness pass could not be made: %s. The "
                 "picture keeps the game's own brightness.\n",
                 width, height, SDL_GetError());
    g_failed = true;
    return false;
  }
  return true;
}

} // namespace

SDL_GPUTexture *gpu_brightness_apply(SDL_GPUCommandBuffer *command,
                                     SDL_GPUTexture *picture, uint32_t width,
                                     uint32_t height) {
  const unsigned percent = g_percent;
  if (percent == x2::config::kBrightnessDefault || !ready(width, height)) {
    return picture;
  }
  SDL_GPUColorTargetInfo target{};
  target.texture = g_result;
  target.load_op = SDL_GPU_LOADOP_DONT_CARE;
  target.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPURenderPass *pass =
      SDL_BeginGPURenderPass(command, &target, 1, nullptr);
  if (pass == nullptr) {
    return picture;
  }
  const float above = static_cast<float>(percent) -
                      static_cast<float>(x2::config::kBrightnessDefault);
  const Uniforms uniforms{std::exp2(-above / kPercentToDouble), {}};
  const SDL_GPUTextureSamplerBinding source{picture, g_sampler};
  SDL_BindGPUGraphicsPipeline(pass, g_pipeline);
  SDL_BindGPUFragmentSamplers(pass, 0, &source, 1);
  SDL_PushGPUFragmentUniformData(command, 0, &uniforms, sizeof uniforms);
  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  SDL_EndGPURenderPass(pass);
  return g_result;
}

void gpu_brightness_apply_in_place(SDL_GPUCommandBuffer *command,
                                   SDL_GPUTexture *picture, uint32_t width,
                                   uint32_t height) {
  SDL_GPUTexture *result =
      gpu_brightness_apply(command, picture, width, height);
  if (result == picture) {
    return;
  }
  SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
  SDL_GPUTextureLocation from{};
  SDL_GPUTextureLocation to{};
  from.texture = result;
  to.texture = picture;
  SDL_CopyGPUTextureToTexture(copy, &from, &to, width, height, 1, false);
  SDL_EndGPUCopyPass(copy);
}

void gpu_brightness_shutdown() {
  if (g_gpu != nullptr) {
    if (g_pipeline != nullptr) {
      SDL_ReleaseGPUGraphicsPipeline(g_gpu, g_pipeline);
    }
    if (g_sampler != nullptr) {
      SDL_ReleaseGPUSampler(g_gpu, g_sampler);
    }
    if (g_result != nullptr) {
      SDL_ReleaseGPUTexture(g_gpu, g_result);
    }
  }
  g_pipeline = nullptr;
  g_sampler = nullptr;
  g_result = nullptr;
  g_failed = false;
}

} // namespace x2::gpu
#endif
