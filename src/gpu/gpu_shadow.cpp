#include "gpu_shadow.h"
#include "../native/x2_log.h"

#include "gpu_depth_binding.h"
#include "gpu_internal.h"
#include "gpu_pass_binds.h"
#include "gpu_shader_data.h"
#include "gpu_vertex_bounds.h"
#include "shadow_policy.h"

#include <stdio.h>
#include <string.h>

#ifndef X2_WITH_SDL
void gpu_shadow_configure(int enabled, uint32_t resolution) {
  (void)enabled;
  (void)resolution;
}
void gpu_shadow_frame_begin(void) {}
void gpu_shadow_set_view(const float *) {}
bool gpu_shadow_light(float *) { return false; }
void gpu_shadow_record(const GpuDraw *draw, struct SDL_GPUBuffer *vertices,
                       uint64_t vertex_serial, struct SDL_GPUBuffer *indices,
                       uint32_t first_index, struct SDL_GPUTexture *texture,
                       struct SDL_GPUSampler *sampler, uint32_t index_count) {
  (void)draw;
  (void)vertices;
  (void)vertex_serial;
  (void)indices;
  (void)first_index;
  (void)texture;
  (void)sampler;
  (void)index_count;
}
void gpu_shadow_frame_submit(void) {}
const GpuShadowReceiver *gpu_shadow_receiver(const GpuDraw *) {
  return nullptr;
}
void gpu_shadow_report(void) {}
void gpu_shadow_shutdown(void) {}
#else

#include <SDL3/SDL.h>

static const uint32_t DEFAULT_RESOLUTION = 2048;
/* The setting is the atlas side; the atlas is 2x2 tiles, one per cascade. */
static const uint32_t ATLAS_TILES = 2;
static const float SHADOW_DARKNESS = 0.55f;

/* What the shadow pass has bound; see gpu_pass_binds.h. */
static x2::gpu::GpuPassBinds g_binds;

static const x2::gpu::GpuShaderWord shadow_depth_vert_code[] =
#include "shaders/shadow_depth_vert.inc"
    ;
static const x2::gpu::GpuShaderWord shadow_depth_frag_code[] =
#include "shaders/shadow_depth_frag.inc"
    ;
static const x2::gpu::GpuShaderWord shadow_vs11_vert_code[] =
#include "shaders/shadow_vs11_vert.inc"
    ;

/* shadow_tiles.glsl's block, by instance of the draw. */
typedef struct {
  float matrix[x2::gpu::GPU_SHADOW_CASCADES][16];
  uint32_t cascade[x2::gpu::GPU_SHADOW_CASCADES];
} ShadowCasterBlock;

/* shadow_depth.frag's block. */
typedef struct {
  uint32_t alpha_test;
  float alpha_ref;
  float pad[2];
} ShadowCasterPixel;

/* What the shadow command buffer last had pushed for the fragment stage. */
static ShadowCasterPixel g_pixel;
static int g_pixel_pushed;

typedef struct {
  uint32_t stride;
  int pos_offset;
  int uv_offset;
  int pos_is_float4;
  int primitive;
  int cull;
  int vs_program; /* the caster's VS 1.1 program runs here too */
  x2::gpu::GpuVsInputLayout vs_inputs;
} ShadowPipeKey;

typedef struct {
  ShadowPipeKey key;
  SDL_GPUGraphicsPipeline *pipeline;
} ShadowPipe;

static int g_enabled = 1;
static uint32_t g_resolution = DEFAULT_RESOLUTION;
static SDL_GPUTexture *g_texture;
static uint32_t g_texture_resolution;
static SDL_GPUSampler *g_sampler;
static SDL_GPUTextureFormat g_format;
static SDL_GPUShader *g_vertex_shader, *g_fragment_shader, *g_vs11_shader;
static SDL_GPUCommandBuffer *g_shadow_command;
static SDL_GPURenderPass *g_shadow_pass;
static x2::gpu::GpuShadowFramePolicy g_frame_policy;
static int g_frame_policy_valid;
static float g_view[16];
static bool g_view_known;
/* Whether the last whole frame had a light. */
static bool g_lit;
/* Whether this frame's draws had a sun so far, and the last one's none. */
static bool g_sun_seen, g_sunless;
static ShadowPipe g_pipelines[48];
static unsigned g_pipeline_count;
static unsigned long g_frames, g_frames_with_light, g_frames_submitted;
static x2::gpu::GpuShadowFramePolicy g_last_policy;
static GpuShadowReceiver g_frame_receiver;
/* The frame command buffer (gpu_frame_epoch) that has a block pushed, and
   whether it is g_frame_receiver's. */
static uint64_t g_pushed_epoch;
static bool g_pushed_receiver;
static unsigned long g_casters, g_receivers, g_programmable_casters;
static unsigned long g_programmable_receivers, g_resource_failures;
static unsigned long g_tile_draws, g_tiles_missed;

static int valid_resolution(uint32_t resolution) {
  return resolution == 512 || resolution == 1024 || resolution == 2048 ||
         resolution == 4096;
}

void gpu_shadow_configure(int enabled, uint32_t resolution) {
  g_enabled = enabled != 0;
  g_resolution = valid_resolution(resolution) ? resolution : DEFAULT_RESOLUTION;
}

static uint32_t tile_side(void) { return g_resolution / ATLAS_TILES; }

static SDL_GPUShader *load_shader(const void *code, size_t size,
                                  SDL_GPUShaderStage stage, unsigned samplers,
                                  unsigned uniforms) {
  SDL_GPUShaderCreateInfo info;
  memset(&info, 0, sizeof info);
  info.code = (const Uint8 *)code;
  info.code_size = size;
  info.entrypoint = "main";
  info.format = x2::gpu::X2_GPU_SHADER_FORMAT;
  info.stage = stage;
  info.num_samplers = samplers;
  info.num_uniform_buffers = uniforms;
  return SDL_CreateGPUShader(g_gpu, &info);
}

static int resources_ready(void) {
  SDL_GPUTextureCreateInfo texture_info;
  SDL_GPUSamplerCreateInfo sampler_info;
  int created = 0;
  if (g_texture && g_texture_resolution != g_resolution) {
    SDL_ReleaseGPUTexture(g_gpu, g_texture);
    g_texture = NULL;
  }
  if (g_texture && g_sampler && g_vertex_shader && g_fragment_shader)
    return 1;
  g_format = x2::gpu::gpu_sampleable_depth_format(g_gpu);
  if (g_format == SDL_GPU_TEXTUREFORMAT_INVALID) {
    x2_log_error("gpu shadow: no sampleable depth-target format.\n");
    g_resource_failures++;
    return 0;
  }
  if (!g_vertex_shader)
    g_vertex_shader =
        load_shader(shadow_depth_vert_code,
                    x2::gpu::X2_GPU_SHADER_SIZE(shadow_depth_vert_code),
                    SDL_GPU_SHADERSTAGE_VERTEX, 0, 1);
  if (!g_fragment_shader)
    g_fragment_shader =
        load_shader(shadow_depth_frag_code,
                    x2::gpu::X2_GPU_SHADER_SIZE(shadow_depth_frag_code),
                    SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1);
  if (!g_vertex_shader || !g_fragment_shader) {
    x2_log_error("gpu shadow: depth shaders could not be created: %s\n",
                 SDL_GetError());
    g_resource_failures++;
    return 0;
  }
  if (!g_texture) {
    memset(&texture_info, 0, sizeof texture_info);
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = g_format;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
                         SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = g_resolution;
    texture_info.height = g_resolution;
    texture_info.layer_count_or_depth = 1;
    texture_info.num_levels = 1;
    g_texture = SDL_CreateGPUTexture(g_gpu, &texture_info);
    if (!g_texture) {
      x2_log_error("gpu shadow: %ux%u depth atlas failed: %s\n", g_resolution,
                   g_resolution, SDL_GetError());
      g_resource_failures++;
      return 0;
    }
    g_texture_resolution = g_resolution;
    created = 1;
  }
  memset(&sampler_info, 0, sizeof sampler_info);
  sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
  sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
  sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
  sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  sampler_info.enable_compare = true;
  sampler_info.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  if (!g_sampler) {
    g_sampler = SDL_CreateGPUSampler(g_gpu, &sampler_info);
    created = 1;
  }
  if (!g_sampler) {
    x2_log_error("gpu shadow: sampler failed: %s\n", SDL_GetError());
    g_resource_failures++;
    return 0;
  }
  if (created)
    x2_log_info("gpu shadow: enabled, %u cascades of %ux%u in a sampleable "
                "depth atlas; solid world packet policy, first title "
                "directional light.\n",
                x2::gpu::GPU_SHADOW_CASCADES, tile_side(), tile_side());
  return 1;
}

/* The VS 1.1 caster's entry: slot 0 the shadow matrix, then the program's
   two blocks. Made on the first such caster. */
static int vs11_shader_ready(void) {
  if (!g_vs11_shader)
    g_vs11_shader =
        load_shader(shadow_vs11_vert_code,
                    x2::gpu::X2_GPU_SHADER_SIZE(shadow_vs11_vert_code),
                    SDL_GPU_SHADERSTAGE_VERTEX, 0, 3);
  if (!g_vs11_shader) {
    x2_log_error("gpu shadow: the VS 1.1 depth shader could not be created: "
                 "%s\n",
                 SDL_GetError());
    g_resource_failures++;
  }
  return g_vs11_shader != NULL;
}

static unsigned fixed_attributes(const GpuDraw *draw,
                                 SDL_GPUVertexAttribute attributes[2]) {
  attributes[0].location = 0;
  attributes[0].buffer_slot = 0;
  attributes[0].format = draw->programmable
                             ? SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4
                             : SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
  attributes[0].offset = (uint32_t)draw->pos_offset;
  attributes[1].location = 1;
  attributes[1].buffer_slot = 0;
  attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
  attributes[1].offset = draw->uv_offset >= 0 ? (uint32_t)draw->uv_offset
                                              : (uint32_t)draw->pos_offset;
  return 2;
}

static SDL_GPUGraphicsPipeline *pipeline_for(const GpuDraw *draw) {
  ShadowPipeKey key;
  SDL_GPUGraphicsPipelineCreateInfo info;
  SDL_GPUVertexBufferDescription vertex_buffer;
  SDL_GPUVertexAttribute attributes[x2::gpu::GPU_VS_INPUTS];
  unsigned i, count;
  memset(&key, 0, sizeof key);
  key.stride = draw->vertex_stride;
  key.pos_offset = draw->pos_offset;
  key.uv_offset = draw->uv_offset;
  key.pos_is_float4 = draw->programmable;
  key.primitive = draw->prim;
  key.cull = draw->cull;
  if (draw->vs_program) {
    key.vs_program = 1;
    key.vs_inputs = draw->vs_program->inputs;
  }
  /* Casters come in runs of one state, so the last answer is tried first. */
  static unsigned s_last;
  if (s_last < g_pipeline_count &&
      memcmp(&g_pipelines[s_last].key, &key, sizeof key) == 0)
    return g_pipelines[s_last].pipeline;
  for (i = 0; i < g_pipeline_count; i++)
    if (memcmp(&g_pipelines[i].key, &key, sizeof key) == 0) {
      s_last = i;
      return g_pipelines[i].pipeline;
    }
  if (g_pipeline_count == sizeof g_pipelines / sizeof g_pipelines[0]) {
    x2_log_error("gpu shadow: depth pipeline cache is full.\n");
    return NULL;
  }
  memset(&info, 0, sizeof info);
  memset(&vertex_buffer, 0, sizeof vertex_buffer);
  memset(attributes, 0, sizeof attributes);
  vertex_buffer.slot = 0;
  vertex_buffer.pitch = draw->vertex_stride;
  vertex_buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  if (draw->vs_program) {
    if (!vs11_shader_ready())
      return NULL;
    x2::gpu::gpu_vs_program_attributes(&draw->vs_program->inputs, attributes);
    count = x2::gpu::GPU_VS_INPUTS;
  } else {
    count = fixed_attributes(draw, attributes);
  }
  info.vertex_input_state.vertex_buffer_descriptions = &vertex_buffer;
  info.vertex_input_state.num_vertex_buffers = 1;
  info.vertex_input_state.vertex_attributes = attributes;
  info.vertex_input_state.num_vertex_attributes = count;
  info.vertex_shader = draw->vs_program ? g_vs11_shader : g_vertex_shader;
  info.fragment_shader = g_fragment_shader;
  info.primitive_type = draw->prim == GPU_PRIM_TRIANGLESTRIP
                            ? SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP
                            : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.cull_mode =
      draw->cull == GPU_CULL_CW    ? SDL_GPU_CULLMODE_BACK
      : draw->cull == GPU_CULL_CCW ? SDL_GPU_CULLMODE_FRONT
                                   : SDL_GPU_CULLMODE_NONE;
  info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
  info.rasterizer_state.enable_depth_bias = true;
  info.rasterizer_state.depth_bias_constant_factor = 1.25f;
  info.rasterizer_state.depth_bias_slope_factor = 1.75f;
  info.target_info.has_depth_stencil_target = true;
  info.target_info.depth_stencil_format = g_format;
  info.depth_stencil_state.enable_depth_test = true;
  info.depth_stencil_state.enable_depth_write = true;
  info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  g_pipelines[g_pipeline_count].key = key;
  g_pipelines[g_pipeline_count].pipeline =
      SDL_CreateGPUGraphicsPipeline(g_gpu, &info);
  if (!g_pipelines[g_pipeline_count].pipeline) {
    x2_log_error("gpu shadow: depth pipeline failed: %s\n", SDL_GetError());
    return NULL;
  }
  return g_pipelines[g_pipeline_count++].pipeline;
}

void gpu_shadow_frame_begin(void) {
  g_lit = g_enabled && g_frame_policy_valid;
  g_sunless = !g_sun_seen;
  g_sun_seen = false;
  g_frame_policy_valid = 0;
  g_shadow_pass = NULL;
  g_shadow_command = NULL;
  g_frames++;
  if (!g_enabled)
    return;
  g_shadow_command = SDL_AcquireGPUCommandBuffer(g_gpu);
  if (!g_shadow_command) {
    x2_log_error("gpu shadow: command buffer failed: %s\n", SDL_GetError());
    g_resource_failures++;
  }
}

void gpu_shadow_set_view(const float view[16]) {
  memcpy(g_view, view, sizeof g_view);
  g_view_known = true;
}

bool gpu_shadow_light(float direction[3]) {
  if (g_lit) {
    memcpy(direction, g_last_policy.light_direction,
           sizeof g_last_policy.light_direction);
  }
  return g_lit;
}

static int begin_pass(void) {
  SDL_GPUDepthStencilTargetInfo depth;
  if (g_shadow_pass)
    return 1;
  memset(&depth, 0, sizeof depth);
  depth.texture = g_texture;
  depth.clear_depth = 1.0f;
  depth.load_op = SDL_GPU_LOADOP_CLEAR;
  depth.store_op = SDL_GPU_STOREOP_STORE;
  depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  g_shadow_pass = SDL_BeginGPURenderPass(g_shadow_command, NULL, 0, &depth);
  x2::gpu::gpu_pass_binds_reset(&g_binds);
  g_pixel_pushed = 0;
  return g_shadow_pass != NULL;
}

/* The receiver-side constants of the frame, built once per frame policy. */
static void build_frame_receiver(void) {
  GpuShadowReceiver *sample = &g_frame_receiver;
  GpuShadowPixelBlock *pixel = &sample->pixel;
  unsigned i;
  memset(sample, 0, sizeof *sample);
  memcpy(sample->world_from_clip, g_frame_policy.inverse_view_projection,
         sizeof sample->world_from_clip);
  memcpy(pixel->depth_plane, g_frame_policy.view_depth_plane,
         sizeof pixel->depth_plane);
  memcpy(pixel->light, g_frame_policy.light_direction,
         sizeof g_frame_policy.light_direction);
  pixel->light[3] = 1.0f / (float)tile_side();
  for (i = 0; i < x2::gpu::GPU_SHADOW_CASCADES; i++) {
    const x2::gpu::GpuShadowCascade *cascade = &g_frame_policy.cascade[i];
    pixel->kernel_step[i] = cascade->kernel_texels / (float)tile_side();
    pixel->cascade[i][0] = cascade->split_far;
    pixel->cascade[i][1] = cascade->blend_start;
    pixel->cascade[i][2] = cascade->depth_bias;
    pixel->cascade[i][3] = cascade->normal_offset;
    memcpy(pixel->view_projection[i], cascade->light_view_projection,
           sizeof pixel->view_projection[i]);
  }
  pixel->darkness = SHADOW_DARKNESS;
}

void gpu_shadow_record(const GpuDraw *draw, SDL_GPUBuffer *vertices,
                       uint64_t vertex_serial, SDL_GPUBuffer *indices,
                       uint32_t first_index, SDL_GPUTexture *texture,
                       SDL_GPUSampler *sampler, uint32_t index_count) {
  SDL_GPUGraphicsPipeline *pipeline;
  SDL_GPUBufferBinding binding;
  SDL_GPUTextureSamplerBinding texture_binding;
  ShadowCasterPixel pixel;
  ShadowCasterBlock block;
  unsigned roles, cascade, tiles = 0;
  x2::gpu::GpuVertexBox box;
  int boxed;
  if (!g_shadow_command || !draw || !vertices)
    return;
  roles = x2::gpu::gpu_shadow_draw_roles(draw);
  g_sun_seen = g_sun_seen || x2::gpu::gpu_shadow_draw_has_sun(draw);
  const x2::gpu::GpuShadowScene scene = {g_view, g_sunless};
  if (!g_frame_policy_valid &&
      x2::gpu::gpu_shadow_frame_policy(draw, g_view_known ? &scene : nullptr,
                                       tile_side(), &g_frame_policy)) {
    g_frame_policy_valid = 1;
    g_frames_with_light++;
    g_last_policy = g_frame_policy;
    build_frame_receiver();
  }
  if (!(roles & x2::gpu::GPU_SHADOW_CASTER) || !g_frame_policy_valid)
    return;
  if (!resources_ready())
    return;
  /* Opened by the first caster even when no tile sees it: receivers sample the
     map from then on. */
  if (!begin_pass()) {
    g_resource_failures++;
    return;
  }
  g_casters++;
  if (draw->programmable)
    g_programmable_casters++;
  memset(&block, 0, sizeof block);
  boxed = x2::gpu::gpu_vertex_bounds(draw, vertex_serial, &box);
  for (cascade = 0; cascade < x2::gpu::GPU_SHADOW_CASCADES; cascade++) {
    x2::gpu::gpu_shadow_draw_matrix(&g_frame_policy, cascade, draw,
                                    block.matrix[tiles]);
    if (!boxed || x2::gpu::gpu_shadow_caster_reaches(
                      &g_frame_policy.cascade[cascade].outline,
                      block.matrix[tiles], &box))
      block.cascade[tiles++] = cascade;
  }
  g_tile_draws += tiles;
  g_tiles_missed += x2::gpu::GPU_SHADOW_CASCADES - tiles;
  if (!tiles)
    return;
  pipeline = pipeline_for(draw);
  if (!pipeline) {
    g_resource_failures++;
    return;
  }
  if (x2::gpu::gpu_pass_binds_pipeline_changed(&g_binds, pipeline))
    SDL_BindGPUGraphicsPipeline(g_shadow_pass, pipeline);
  memset(&binding, 0, sizeof binding);
  binding.buffer = vertices;
  if (x2::gpu::gpu_pass_binds_vertex_changed(&g_binds, vertices, vertex_serial))
    SDL_BindGPUVertexBuffers(g_shadow_pass, 0, &binding, 1);
  if (draw->vs_program)
    x2::gpu::gpu_vs_program_push(g_shadow_command, draw->vs_program,
                                 draw->vs_constants);
  memset(&texture_binding, 0, sizeof texture_binding);
  texture_binding.texture = texture;
  texture_binding.sampler = sampler;
  {
    const void *const pair[2] = {texture, sampler};
    if (x2::gpu::gpu_pass_binds_samplers_changed(&g_binds, pair, 1))
      SDL_BindGPUFragmentSamplers(g_shadow_pass, 0, &texture_binding, 1);
  }
  memset(&pixel, 0, sizeof pixel);
  pixel.alpha_test = draw->alpha_test != 0;
  pixel.alpha_ref = draw->alpha_test ? draw->alpha_ref : 0.0f;
  if (!g_pixel_pushed || memcmp(&g_pixel, &pixel, sizeof pixel) != 0) {
    SDL_PushGPUFragmentUniformData(g_shadow_command, 0, &pixel, sizeof pixel);
    g_pixel = pixel;
    g_pixel_pushed = 1;
  }
  if (indices) {
    binding.buffer = indices;
    if (x2::gpu::gpu_pass_binds_index_changed(&g_binds, indices,
                                              draw->index_is_32bit ? 4u : 2u))
      SDL_BindGPUIndexBuffer(g_shadow_pass, &binding,
                             draw->index_is_32bit
                                 ? SDL_GPU_INDEXELEMENTSIZE_32BIT
                                 : SDL_GPU_INDEXELEMENTSIZE_16BIT);
  }
  SDL_PushGPUVertexUniformData(g_shadow_command, 0, &block, sizeof block);
  if (indices)
    SDL_DrawGPUIndexedPrimitives(g_shadow_pass, index_count, tiles, first_index,
                                 (int32_t)draw->base_vertex, 0);
  else
    SDL_DrawGPUPrimitives(g_shadow_pass, index_count, tiles, draw->first_vertex,
                          0);
}

void gpu_shadow_frame_submit(void) {
  if (!g_shadow_command)
    return;
  if (g_shadow_pass) {
    SDL_EndGPURenderPass(g_shadow_pass);
    g_shadow_pass = NULL;
    if (!SDL_SubmitGPUCommandBuffer(g_shadow_command)) {
      x2_log_error("gpu shadow: submission failed: %s\n", SDL_GetError());
      g_resource_failures++;
    } else
      g_frames_submitted++;
  } else {
    SDL_CancelGPUCommandBuffer(g_shadow_command);
  }
  g_shadow_command = NULL;
}

const GpuShadowReceiver *gpu_shadow_receiver(const GpuDraw *draw) {
  if (!g_enabled || !g_frame_policy_valid || !g_shadow_pass ||
      !(x2::gpu::gpu_shadow_draw_roles(draw) & x2::gpu::GPU_SHADOW_RECEIVER))
    return nullptr;
  g_receivers++;
  if (draw->programmable)
    g_programmable_receivers++;
  return &g_frame_receiver;
}

void gpu_shadow_push_receiver(SDL_GPUCommandBuffer *command,
                              const GpuShadowReceiver *receiver) {
  static const GpuShadowPixelBlock kNone{};
  const bool fresh = g_pushed_epoch != gpu_frame_epoch();
  if (!fresh && (receiver == nullptr || g_pushed_receiver)) {
    return;
  }
  g_pushed_epoch = gpu_frame_epoch();
  g_pushed_receiver = receiver != nullptr;
  SDL_PushGPUFragmentUniformData(
      command, 1, receiver != nullptr ? &receiver->pixel : &kNone,
      sizeof kNone);
}

SDL_GPUTextureSamplerBinding gpu_shadow_binding(int enabled) {
  if (enabled) {
    return (SDL_GPUTextureSamplerBinding){g_texture, g_sampler};
  }
  return x2::gpu::gpu_depth_binding_get();
}

void gpu_shadow_report(void) {
  x2_log_info("  gpu shadow: %s, %ux%u; %lu/%lu frames selected a title "
              "directional light, %lu submitted; %lu caster (%lu programmable) "
              "and %lu receiver (%lu programmable) draw(s), %lu resource/pass "
              "failure(s); %lu caster(s) kept the pipeline, %lu the vertex "
              "buffer, %lu the index buffer and %lu the sampler\n",
              g_enabled ? "enabled" : "disabled", g_resolution, g_resolution,
              g_frames_with_light, g_frames, g_frames_submitted, g_casters,
              g_programmable_casters, g_receivers, g_programmable_receivers,
              g_resource_failures, g_binds.pipelines_kept,
              g_binds.vertices_kept, g_binds.indices_kept,
              g_binds.samplers_kept);
  x2_log_info("  gpu shadow: those casters were drawn into %lu tile(s); no "
              "shadow of theirs could be sampled in the other %lu\n",
              g_tile_draws, g_tiles_missed);
  x2::gpu::gpu_vertex_bounds_report();
  if (g_frames_with_light) {
    char cascades[x2::gpu::GPU_SHADOW_CASCADES * 112];
    size_t used = 0;
    unsigned i;
    cascades[0] = '\0';
    for (i = 0; i < x2::gpu::GPU_SHADOW_CASCADES && used < sizeof cascades;
         i++) {
      const x2::gpu::GpuShadowCascade *c = &g_last_policy.cascade[i];
      int n =
          snprintf(cascades + used, sizeof cascades - used,
                   "%s [%u] depth %.0f..%.0f: %.0f x %.0f world units "
                   "(%.2f x %.2f per texel)",
                   i ? ";" : "", i, c->slice_near, c->split_far, c->extent[0],
                   c->extent[1], c->extent[0] / (float)tile_side(),
                   c->extent[1] / (float)tile_side());
      if (n < 0)
        break;
      used += (size_t)n;
    }
    x2_log_info("  gpu shadow: last map spans%s; camera view %.0f..%.0f "
                "deep\n",
                cascades, g_last_policy.view_near, g_last_policy.view_far);
  }
}

void gpu_shadow_shutdown(void) {
  unsigned i;
  if (!g_gpu)
    return;
  if (g_shadow_pass)
    SDL_EndGPURenderPass(g_shadow_pass);
  if (g_shadow_command)
    SDL_CancelGPUCommandBuffer(g_shadow_command);
  g_shadow_pass = NULL;
  g_shadow_command = NULL;
  for (i = 0; i < g_pipeline_count; i++)
    SDL_ReleaseGPUGraphicsPipeline(g_gpu, g_pipelines[i].pipeline);
  g_pipeline_count = 0;
  if (g_sampler)
    SDL_ReleaseGPUSampler(g_gpu, g_sampler);
  if (g_texture)
    SDL_ReleaseGPUTexture(g_gpu, g_texture);
  if (g_vertex_shader)
    SDL_ReleaseGPUShader(g_gpu, g_vertex_shader);
  if (g_fragment_shader)
    SDL_ReleaseGPUShader(g_gpu, g_fragment_shader);
  if (g_vs11_shader)
    SDL_ReleaseGPUShader(g_gpu, g_vs11_shader);
  g_sampler = NULL;
  g_texture = NULL;
  g_texture_resolution = 0;
  g_vertex_shader = g_fragment_shader = g_vs11_shader = NULL;
  g_format = SDL_GPU_TEXTUREFORMAT_INVALID;
}

#endif
