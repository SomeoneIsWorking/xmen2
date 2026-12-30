#ifndef X2_GPU_SHADOW_H
#define X2_GPU_SHADOW_H

#include "gpu_draw.h"
#include "shadow_policy.h"

#include <stdint.h>

/* The fragment stage's second uniform block, the same for every receiver of a
   frame; layout matches d3d8_fixed.frag's ShadowState. */
typedef struct {
  float darkness;
  uint32_t pad[3];
  /* World position to camera view depth. */
  float depth_plane[4];
  /* xyz: the light's travel direction; w: one tile texel in tile UV. */
  float light[4];
  /* Filter tap spacing per cascade, in tile UV. */
  float kernel_step[4];
  /* Per cascade: split far, blend start, depth bias, normal offset. */
  float cascade[x2::gpu::GPU_SHADOW_CASCADES][4];
  float view_projection[x2::gpu::GPU_SHADOW_CASCADES][16];
} GpuShadowPixelBlock;

/* What the frame's shadow receivers are drawn with. */
typedef struct {
  /* Clip to world, for programmable receivers whose VS output is clip space. */
  float world_from_clip[16];
  GpuShadowPixelBlock pixel;
} GpuShadowReceiver;

struct SDL_GPUBuffer;
struct SDL_GPUSampler;
struct SDL_GPUTexture;

void gpu_shadow_configure(int enabled, uint32_t resolution);
void gpu_shadow_frame_begin(void);
/* The scene's world to the camera's space, in which the title hands over its
   draws and lights; set while the frame's scene is walked, before its draws. */
void gpu_shadow_set_view(const float view[16]);
/* The way the light travels, in the camera's space, as of the last frame that
   had one; false while no shadows are drawn. */
bool gpu_shadow_light(float direction[3]);
void gpu_shadow_record(const GpuDraw *draw, struct SDL_GPUBuffer *vertices,
                       uint64_t vertex_serial, struct SDL_GPUBuffer *indices,
                       uint32_t first_index, struct SDL_GPUTexture *texture,
                       struct SDL_GPUSampler *sampler, uint32_t index_count);
void gpu_shadow_frame_submit(void);
/* The frame's, or NULL when `draw` receives no shadow. */
const GpuShadowReceiver *gpu_shadow_receiver(const GpuDraw *draw);
#ifdef X2_WITH_SDL
#include <SDL3/SDL.h>
SDL_GPUTextureSamplerBinding gpu_shadow_binding(int enabled);
/* Before each draw: the frame's command buffer holds `receiver`'s block, or
   any block at all when it is NULL. */
void gpu_shadow_push_receiver(SDL_GPUCommandBuffer *command,
                              const GpuShadowReceiver *receiver);
#endif
void gpu_shadow_report(void);
void gpu_shadow_shutdown(void);

#endif
