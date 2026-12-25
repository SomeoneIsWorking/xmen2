/* What anti-aliasing does to the edge of a triangle, to the edge the alpha test
   cuts, to an edge painted in a texture, and to a frame whose pass is opened
   twice (plans 0253 and 0260). */
#include "gpu_selftests.h"

#include "../native/x2_log.h"
#include "gpu_device.h"
#include "gpu_draw.h"
#include "gpu_multisample.h"
#include "gpu_selftest_pixels.h"

#include <cstring>
#include <initializer_list>

#ifdef X2_WITH_SDL
namespace {

using x2::gpu::OFF_H, x2::gpu::OFF_W, x2::gpu::px_is;

constexpr uint32_t kBlue = 0xFF0000FFu;
constexpr uint32_t kRed = 0xFFFF0000u;

struct Vertex {
  float x, y, z, rhw;
  uint32_t color;
  float u, v;
};

enum class Edge { Triangle, AlphaTest, Painted };

const char *name_of(Edge edge) {
  switch (edge) {
  case Edge::Triangle:
    return "triangle";
  case Edge::AlphaTest:
    return "alpha test";
  case Edge::Painted:
    return "painted";
  }
  return "?";
}

/* The painted edge: its left texel red, its right one blue. */
constexpr uint32_t kTexels[2] = {kRed, kBlue};
constexpr float kPaintedFar = 0.5F + (OFF_H - 7.0F) / (2.0F * OFF_H);

/* Three triangles that each leave the lower left half of the target red: by
   their own edge, by the alpha test, and by the texture. */
constexpr Vertex kVertices[9] = {
    {0.0F, 0.0F, 0.5F, 1.0F, kRed},
    {OFF_W, OFF_H - 7.0F, 0.5F, 1.0F, kRed},
    {0.0F, OFF_H * 2.0F, 0.5F, 1.0F, kRed},
    {0.0F, 0.0F, 0.5F, 1.0F, 0x60FF0000u},
    {OFF_W * 2.0F, 0.0F, 0.5F, 1.0F, 0x00FF0000u},
    {0.0F, OFF_H * 2.0F, 0.5F, 1.0F, kRed},
    {0.0F, 0.0F, 0.5F, 1.0F, 0xFFFFFFFFu, 0.5F, 0.5F},
    {OFF_W * 2.0F, 0.0F, 0.5F, 1.0F, 0xFFFFFFFFu, kPaintedFar, 0.5F},
    {0.0F, OFF_H * 2.0F, 0.5F, 1.0F, 0xFFFFFFFFu, 0.0F, 0.5F},
};

/* One of them over a blue target, and a clear of the depth alone after it. */
bool draw_edge(GpuBuffer vb, GpuTexture texture, Edge edge, unsigned samples,
               bool every_sample, uint32_t *image, size_t bytes) {
  x2::gpu::gpu_multisample_configure(samples, every_sample);
  if (!gpu_offscreen_begin(OFF_W, OFF_H, 0.0F, 0.0F, 1.0F, 1.0F)) {
    return false;
  }
  GpuDraw d;
  std::memset(&d, 0, sizeof d);
  d.vertices = vb;
  d.vertex_stride = sizeof(Vertex);
  d.prim = GPU_PRIM_TRIANGLELIST;
  d.prim_count = 1;
  d.color_offset = 16;
  d.specular_offset = -1;
  d.uv_offset = -1;
  d.normal_offset = -1;
  d.texop = GPU_TEXOP_NONE;
  d.cull = GPU_CULL_NONE;
  d.depth_func = GPU_CMP_ALWAYS;
  d.pretransformed = 1;
  d.first_vertex = 3 * static_cast<int>(edge);
  d.alpha_test = edge == Edge::AlphaTest;
  d.alpha_ref = 0.5F;
  if (edge == Edge::Painted) {
    d.uv_offset = 20;
    d.texture = texture;
    d.texop = GPU_TEXOP_MODULATE;
    d.texture_clamp = 1;
    d.texture_point = 1;
    d.texture_min_filter = 1;
  }
  const bool drawn = gpu_draw(&d) != 0;
  gpu_frame_clear(2u, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0);
  const bool read = drawn && gpu_offscreen_read(image, bytes) != 0;
  gpu_offscreen_end();
  return read;
}

/* Both sides of the edge are whole; the pixels that are neither colour are
   counted into `mixed`. */
bool sides_whole(uint32_t *image, int *mixed) {
  *mixed = 0;
  for (int i = 0; i < OFF_W * OFF_H; i++) {
    image[i] |= 0xFF000000u; /* the alpha is not what is looked at */
    *mixed += image[i] != kRed && image[i] != kBlue;
  }
  return px_is(image, 2, OFF_H - 3, kRed, "inside the triangle") &&
         px_is(image, OFF_W - 3, 2, kBlue, "outside the triangle");
}

int check(GpuBuffer vb, GpuTexture texture, Edge edge, unsigned samples,
          bool every_sample) {
  static uint32_t image[OFF_W * OFF_H];
  int mixed = 0;
  if (!draw_edge(vb, texture, edge, samples, every_sample, image,
                 sizeof image) ||
      !sides_whole(image, &mixed)) {
    x2_log_error("gpu multisample selftest: %u samples, %s: no good picture\n",
                 samples, name_of(edge));
    return 1;
  }
  const bool smoothed = samples != 0 && (edge != Edge::Painted || every_sample);
  if ((mixed != 0) != smoothed) {
    x2_log_error("gpu multisample selftest: %u samples, %s: %d pixel(s) of the "
                 "edge are between the two colours\n",
                 samples, name_of(edge), mixed);
    return 1;
  }
  return 0;
}

} // namespace
#endif

int gpu_multisample_selftest(void) {
#ifndef X2_WITH_SDL
  return 77;
#else
  if (!gpu_device_create()) {
    x2_log_info("gpu multisample selftest: FAILED -- no GPU device.\n");
    return 1;
  }
  const GpuBuffer vb = gpu_buffer_create(GPU_BUF_VERTEX, sizeof kVertices);
  int fails = !vb || !gpu_buffer_upload(vb, 0, kVertices, sizeof kVertices);
  const GpuTexture texture = gpu_texture_create(2, 1, GPU_FMT_BGRA8, 1);
  fails += !texture || !gpu_texture_upload(texture, 0, kTexels, sizeof kTexels);
  int tried = 0;
  for (const unsigned samples : {2u, 4u, 8u}) {
    if (!fails && x2::gpu::gpu_multisample_supported(samples) == samples) {
      for (const Edge edge : {Edge::Triangle, Edge::AlphaTest, Edge::Painted}) {
        fails += check(vb, texture, edge, samples, true);
        fails += check(vb, texture, edge, samples, false);
        fails += check(vb, texture, edge, 0, true);
      }
      tried++;
    }
  }
  x2::gpu::gpu_multisample_configure(0, false);
  gpu_device_destroy();
  if (!fails && tried == 0) {
    x2_log_info("gpu multisample selftest: this device has no anti-aliasing\n");
    return 77;
  }
  x2_log_info("gpu multisample selftest: %s\n",
              fails ? "FAILED"
                    : "PASSED -- all edges are smoothed, off is exact, and a "
                      "clear in the middle of the frame keeps the picture");
  return fails ? 1 : 0;
#endif
}
