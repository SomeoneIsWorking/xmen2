/* What the near plane cuts away (issue #249). */
#include "gpu_selftests.h"

#include "../native/x2_log.h"
#include "gpu_device.h"
#include "gpu_draw.h"
#include "gpu_selftest_pixels.h"

#include <string.h>

#ifdef X2_WITH_SDL
namespace {

constexpr uint32_t kBlue = 0xFF0000FFu;
constexpr uint32_t kRed = 0xFFFF0000u;

struct Vertex {
  float x, y, z, rhw;
  uint32_t color;
};

/* A model-space triangle in front of the near plane over the whole target,
   then a pre-transformed one at the depth the game gives its pointer. */
bool draw_both(GpuBuffer vb, uint32_t *image, size_t bytes) {
  using x2::gpu::OFF_H, x2::gpu::OFF_W;
  static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0,
                                     0, 0, 1, 0, 0, 0, 0, 1};
  const Vertex vertices[6] = {
      {-1.0F, 3.0F, -0.5F, 1.0F, kRed},
      {3.0F, -1.0F, -0.5F, 1.0F, kRed},
      {-1.0F, -1.0F, -0.5F, 1.0F, kRed},
      {OFF_W * 0.5F, 2.0F, -0.1F, 1.0F, kRed},
      {OFF_W - 2.0F, OFF_H - 2.0F, -0.1F, 1.0F, kRed},
      {2.0F, OFF_H - 2.0F, -0.1F, 1.0F, kRed},
  };
  if (!vb || !gpu_buffer_upload(vb, 0, vertices, sizeof vertices) ||
      !gpu_offscreen_begin(OFF_W, OFF_H, 0.0F, 0.0F, 1.0F, 1.0F)) {
    return false;
  }
  GpuDraw d;
  memset(&d, 0, sizeof d);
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
  memcpy(d.mvp, identity, sizeof d.mvp);
  memcpy(d.world, identity, sizeof d.world);
  bool drawn = gpu_draw(&d) != 0;
  d.first_vertex = 3;
  d.pretransformed = 1;
  drawn = drawn && gpu_draw(&d) != 0 && gpu_offscreen_read(image, bytes) != 0;
  gpu_offscreen_end();
  return drawn;
}

} // namespace
#endif

int gpu_near_clip_selftest(void) {
#ifndef X2_WITH_SDL
  x2_log_info("gpu near clip selftest: SKIPPED -- built without SDL. This is "
              "not a pass.\n");
  return 77;
#else
  using x2::gpu::OFF_H, x2::gpu::OFF_W, x2::gpu::px_is;
  static uint32_t img[OFF_W * OFF_H];
  if (!gpu_device_create()) {
    x2_log_info("gpu near clip selftest: FAILED -- no GPU device.\n");
    return 1;
  }
  int fails = 0;
  if (draw_both(gpu_buffer_create(GPU_BUF_VERTEX, 6 * sizeof(Vertex)), img,
                sizeof img)) {
    fails += !px_is(img, 1, 1, kBlue,
                    "a model-space triangle in front of the near plane");
    fails += !px_is(img, OFF_W / 2, OFF_H / 2, kRed,
                    "a pre-transformed triangle at the same depth");
  } else {
    fails = 1;
  }
  gpu_device_destroy();
  x2_log_info("gpu near clip selftest: %s\n",
              fails ? "FAILED"
                    : "PASSED -- the near plane cuts model-space geometry "
                      "and leaves screen-space geometry whole");
  return fails ? 1 : 0;
#endif
}
