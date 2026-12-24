/*
 * Which depth format this device actually has, and the target made from it.
 *
 * Its own owner because the answer is a property of the DRIVER, cached for the
 * device's lifetime, and every other module only ever asks. Keeping it beside
 * the device's lifetime left an unrelated piece of driver interrogation inside
 * the file that owns frames.
 */
#include "gpu_depth.h"

#include "gpu_internal.h"
#include "gpu_present.h"
#include "x2_log.h"

static SDL_GPUTextureFormat g_depth_fmt;

namespace x2::gpu {

void gpu_depth_forget(void) { g_depth_fmt = SDL_GPU_TEXTUREFORMAT_INVALID; }

} // namespace x2::gpu

/*
 * The depth/stencil buffer.
 *
 * D3D8 gives the device an automatic depth surface (the game asks for
 * D3DFMT_D16 via depth=auto) and then depth-tests every piece of world
 * geometry against it. Without one, 476,531 draws in a menu run asked for a
 * depth test that could not happen and drew in submission order instead --
 * which is not a subtle difference: it is what makes the far wall paint over
 * the character standing in front of it.
 *
 * The format is CHOSEN by asking the driver, not assumed: D24_UNORM_S8_UINT is
 * the usual one but is not universal, so the alternatives are tried in turn
 * and the failure to find any is reported by name rather than left to show up
 * as a pass that will not begin.
 */
/*
 * The format is resolved on FIRST ASK, not on first pass.
 *
 * A pipeline is built before the pass it will draw into is opened, and it has
 * to declare the same depth format the pass attaches -- so if the format were
 * only decided when the pass opened, the first pipeline of the run would
 * declare "no depth" and then be bound against a pass that has one. That is a
 * validation error, and it would have been the FIRST draw of every run.
 */
SDL_GPUTextureFormat gpu_depth_format(void) {
  static const SDL_GPUTextureFormat WANT[] = {
      SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT,
      SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT,
      SDL_GPU_TEXTUREFORMAT_D24_UNORM,
      SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
      SDL_GPU_TEXTUREFORMAT_D16_UNORM,
  };
  unsigned i;

  if (g_depth_fmt != SDL_GPU_TEXTUREFORMAT_INVALID)
    return g_depth_fmt;
  if (!g_gpu)
    return SDL_GPU_TEXTUREFORMAT_INVALID;
  for (i = 0; i < sizeof WANT / sizeof WANT[0]; i++) {
    if (SDL_GPUTextureSupportsFormat(
            g_gpu, WANT[i], SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
      g_depth_fmt = WANT[i];
      return g_depth_fmt;
    }
  }
  {
    static int told;
    if (!told++)
      x2_log_error("gpu: this device supports NONE of the five depth "
                   "formats asked for, so there is no depth buffer "
                   "and everything draws in submission order.\n");
  }
  return SDL_GPU_TEXTUREFORMAT_INVALID;
}

SDL_GPUTexture *gpu_depth_target(uint32_t w, uint32_t h) {
  if (!g_gpu || !w || !h)
    return NULL;
  if (gpu_depth_format() == SDL_GPU_TEXTUREFORMAT_INVALID)
    return NULL;
  return gpu_present_depth_target(g_gpu, w, h, g_depth_fmt);
}
