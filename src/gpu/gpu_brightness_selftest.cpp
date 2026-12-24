/* What the player's brightness does to a picture (plan 0254): black and white
   stay, a dark grey goes up or down, and the default is the picture itself. */
#include "gpu_selftests.h"

#include "../native/x2_log.h"
#include "gpu_brightness.h"
#include "gpu_device.h"
#include "gpu_draw.h"

#ifdef X2_WITH_SDL
#include "gpu_internal.h"

#include <cstdlib>

namespace {

constexpr uint32_t kSize = 8;

/* A picture of 64/255 red, no green and full blue, at `percent`: its red, or
   -1 when the pass changed the other two or did not reach every pixel. */
int red_at(unsigned percent) {
  uint32_t image[kSize * kSize] = {};
  x2::gpu::gpu_brightness_configure(percent);
  if (!gpu_offscreen_begin(kSize, kSize, 64.0F / 255.0F, 0.0F, 1.0F, 1.0F)) {
    return -1;
  }
  gpu_pass_begin();
  SDL_EndGPURenderPass(g_pass);
  g_pass = nullptr;
  x2::gpu::gpu_brightness_apply_in_place(g_cmd, g_swap, kSize, kSize);
  const bool read = gpu_offscreen_read(image, sizeof image) != 0;
  gpu_offscreen_end();
  if (!read || (image[0] & 0xFF00FFFFu) != 0xFF0000FFu) {
    return -1;
  }
  for (const uint32_t pixel : image) {
    if (pixel != image[0]) {
      return -1;
    }
  }
  return static_cast<int>((image[0] >> 16) & 0xFFu);
}

bool near(int value, int wanted) { return std::abs(value - wanted) <= 1; }

} // namespace
#endif

int gpu_brightness_selftest(void) {
#ifndef X2_WITH_SDL
  return 77;
#else
  if (!gpu_device_create()) {
    x2_log_info("gpu brightness selftest: FAILED -- no GPU device.\n");
    return 1;
  }
  const int most = red_at(x2::config::kBrightnessMax);
  const int least = red_at(x2::config::kBrightnessMin);
  const int own = red_at(x2::config::kBrightnessDefault);
  gpu_device_destroy();
  const bool passed = near(most, 128) && near(least, 16) && own == 64;
  x2_log_info("gpu brightness selftest: %s -- a grey of 64 is %d at most, %d "
              "at least and %d at the default.\n",
              passed ? "PASSED" : "FAILED", most, least, own);
  return passed ? 0 : 1;
#endif
}
