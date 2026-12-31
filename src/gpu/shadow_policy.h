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

/* A scene as the title sets it up, before any of its draws. */
struct GpuShadowScene {
  /* The scene's world, z up, to the camera's space. The title places its draws
     relative to the camera, so this is what keeps the texels still on the
     ground while the camera moves. */
  float view[16];
  /* The camera's space, in which draws have their world matrix, to clip. */
  float view_projection[16];
  /* The way the scene's sun travels, in the scene's world. A scene without one
     is lit from straight above. */
  bool has_sun;
  float sun[3];
};

/* Fits the cascades to the scene's camera and light; `resolution` is one
 * cascade tile's side in texels. 0 for a camera that cannot be undone. */
int gpu_shadow_frame_policy(const GpuShadowScene *scene, uint32_t resolution,
                            GpuShadowFramePolicy *out);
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
