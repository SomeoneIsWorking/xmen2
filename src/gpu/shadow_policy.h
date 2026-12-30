#pragma once

#include "gpu_draw.h"
#include "gpu_vertex_bounds.h"

#include <cstdint>

namespace x2::gpu {

inline constexpr int GPU_SHADOW_NONE = 0;
inline constexpr int GPU_SHADOW_CASTER = 1;
inline constexpr int GPU_SHADOW_RECEIVER = 2;

inline constexpr int GPU_SHADOW_CASCADES = 4;

/* The part of a cascade's light clip box its receivers sample: the slice of the
 * view it serves, seen from the light and grown by the filter's reach. */
struct GpuShadowOutline {
  /* Inside is edge[0] * x + edge[1] * y <= edge[2] for every edge. */
  float edge[8][3];
  unsigned edges;
  float deepest;
};

struct GpuShadowCascade {
  float light_view_projection[16];
  GpuShadowOutline outline;
  /* Camera view depths: where the slice starts, where the blend into the next
   * cascade begins, and where this cascade ends. */
  float slice_near, blend_start, split_far;
  /* World units the map spans across and up, one texel's size, and the world
   * depth the light clip box covers. */
  float extent[2];
  float texel_world;
  float depth_range;
  /* Receiver terms: NDC depth bias, world normal offset at grazing light and
   * the filter tap spacing in texels. */
  float depth_bias, normal_offset, kernel_texels;
};

struct GpuShadowFramePolicy {
  GpuShadowCascade cascade[GPU_SHADOW_CASCADES];
  float inverse_view_projection[16];
  float light_direction[3];
  /* World position to camera view depth: dot(vec4(position, 1), plane). */
  float view_depth_plane[4];
  float view_near, view_far;
};

/* Enhancement policy, deliberately independent of SDL resource mechanics. */
unsigned gpu_shadow_draw_roles(const GpuDraw *draw);
/* Whether a sun is among the draw's lights. */
bool gpu_shadow_draw_has_sun(const GpuDraw *draw);

/* What a draw alone does not tell. */
struct GpuShadowScene {
  /* The scene's world, z up, to the camera's space. The title places its draws
     relative to the camera, so this is what keeps the texels still on the
     ground while the camera moves. */
  const float *view;
  /* No draw of the scene has a sun: its light falls from straight above. */
  bool sunless;
};

/* Fits the frame's cascades from the draw's camera; `resolution` is one
 * cascade tile's side in texels. A null `scene` takes the draws' space for the
 * scene's own. */
int gpu_shadow_frame_policy(const GpuDraw *draw, const GpuShadowScene *scene,
                            uint32_t resolution, GpuShadowFramePolicy *out);
void gpu_shadow_draw_matrix(const GpuShadowFramePolicy *frame, unsigned cascade,
                            const GpuDraw *draw, float out[16]);
/* 0 when no shadow of `box`, carried by gpu_shadow_draw_matrix's result, can
 * fall where the cascade is sampled: seen from the light it lies wholly past
 * one edge of the outline, or behind everything in it. A caster nearer the
 * light than the clip box is never excluded: the pass clamps its depth, and it
 * still shadows. */
int gpu_shadow_caster_reaches(const GpuShadowOutline *outline,
                              const float matrix[16], const GpuVertexBox *box);

} // namespace x2::gpu
