#include "gpu_texture_format.h"

#ifdef X2_WITH_SDL
#include "../native/x2_log.h"
#include "gpu_internal.h"
#endif

namespace x2::gpu {

uint32_t gpu_texture_expanded_from(GpuFormat format) {
  switch (format) {
  case GPU_FMT_BGR8:
    return 3u;
  case GPU_FMT_R5G6B5:
  case GPU_FMT_X1R5G5B5:
  case GPU_FMT_A1R5G5B5:
  case GPU_FMT_A4R4G4B4:
    return 2u;
  case GPU_FMT_A8:
    return 1u;
  default:
    return 0u;
  }
}

/* `bits` of `pixel` from `shift` up, spread over the whole of a byte. */
static uint8_t channel(uint32_t pixel, uint32_t shift, uint32_t bits) {
  const uint32_t most = (1u << bits) - 1u;
  return (uint8_t)((((pixel >> shift) & most) * 255u + most / 2u) / most);
}

void gpu_texture_expand(GpuFormat format, const uint8_t *source,
                        uint8_t *destination, uint32_t pixels) {
  const uint32_t step = gpu_texture_expanded_from(format);
  for (uint32_t i = 0; i < pixels; i++, source += step, destination += 4) {
    const uint32_t pixel =
        step == 2u ? source[0] | (uint32_t)source[1] << 8 : 0u;
    destination[3] = 0xffu;
    switch (format) {
    case GPU_FMT_BGR8:
      destination[0] = source[0];
      destination[1] = source[1];
      destination[2] = source[2];
      break;
    case GPU_FMT_R5G6B5:
      destination[0] = channel(pixel, 0, 5);
      destination[1] = channel(pixel, 5, 6);
      destination[2] = channel(pixel, 11, 5);
      break;
    case GPU_FMT_A1R5G5B5:
    case GPU_FMT_X1R5G5B5:
      destination[0] = channel(pixel, 0, 5);
      destination[1] = channel(pixel, 5, 5);
      destination[2] = channel(pixel, 10, 5);
      if (format == GPU_FMT_A1R5G5B5)
        destination[3] = channel(pixel, 15, 1);
      break;
    case GPU_FMT_A4R4G4B4:
      destination[0] = channel(pixel, 0, 4);
      destination[1] = channel(pixel, 4, 4);
      destination[2] = channel(pixel, 8, 4);
      destination[3] = channel(pixel, 12, 4);
      break;
    case GPU_FMT_A8:
      destination[0] = destination[1] = destination[2] = 0;
      destination[3] = source[0];
      break;
    default:
      return;
    }
  }
}

const char *gpu_texture_format_name(GpuFormat f) {
  switch (f) {
  case GPU_FMT_NONE:
    return "none";
  case GPU_FMT_BGRA8:
    return "BGRA8";
  case GPU_FMT_RGBA8:
    return "RGBA8";
  case GPU_FMT_BGR8:
    return "BGR8";
  case GPU_FMT_BC1:
    return "BC1/DXT1";
  case GPU_FMT_BC2:
    return "BC2/DXT3";
  case GPU_FMT_BC3:
    return "BC3/DXT5";
  case GPU_FMT_R5G6B5:
    return "R5G6B5";
  case GPU_FMT_X1R5G5B5:
    return "X1R5G5B5";
  case GPU_FMT_A1R5G5B5:
    return "A1R5G5B5";
  case GPU_FMT_A4R4G4B4:
    return "A4R4G4B4";
  case GPU_FMT_A8:
    return "A8";
  }
  return "unknown";
}

uint32_t gpu_texture_level_bytes(GpuFormat fmt, uint32_t w, uint32_t h) {
  uint32_t blocks = ((w + 3u) / 4u) * ((h + 3u) / 4u);
  if (gpu_texture_expanded_from(fmt))
    return w * h * 4u;
  switch (fmt) {
  case GPU_FMT_BGRA8:
  case GPU_FMT_RGBA8:
    return w * h * 4u;
  case GPU_FMT_BC1:
    return blocks * 8u;
  case GPU_FMT_BC2:
  case GPU_FMT_BC3:
    return blocks * 16u;
  default:
    return 0;
  }
}

#ifdef X2_WITH_SDL
SDL_GPUTextureFormat gpu_texture_sdl_format(GpuFormat f) {
  if (gpu_texture_expanded_from(f))
    return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
  switch (f) {
  case GPU_FMT_BGRA8:
    return SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
  case GPU_FMT_RGBA8:
    return SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  case GPU_FMT_BC1:
    return SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM;
  case GPU_FMT_BC2:
    return SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM;
  case GPU_FMT_BC3:
    return SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM;
  default:
    break;
  }
  return SDL_GPU_TEXTUREFORMAT_INVALID;
}

#endif

} // namespace x2::gpu

#ifdef X2_WITH_SDL

static int g_format_support_report_requested;

void gpu_texture_request_format_support_report(void) {
  static const GpuFormat formats[] = {GPU_FMT_BGRA8, GPU_FMT_RGBA8,
                                      GPU_FMT_BGR8,  GPU_FMT_BC1,
                                      GPU_FMT_BC2,   GPU_FMT_BC3};
  unsigned int i;

  g_format_support_report_requested = 1;
  if (!g_gpu) {
    return;
  }
  g_format_support_report_requested = 0;
  for (i = 0; i < sizeof formats / sizeof formats[0]; ++i) {
    SDL_GPUTextureFormat format = x2::gpu::gpu_texture_sdl_format(formats[i]);
    int supported =
        SDL_GPUTextureSupportsFormat(g_gpu, format, SDL_GPU_TEXTURETYPE_2D,
                                     SDL_GPU_TEXTUREUSAGE_SAMPLER)
            ? 1
            : 0;
    x2_log_error("gpu: texture format %s (%d) 2D sampler: %s\n",
                 x2::gpu::gpu_texture_format_name(formats[i]), (int)format,
                 supported ? "supported" : "UNSUPPORTED");
  }
}

void gpu_texture_flush_format_support_report(void) {
  if (g_format_support_report_requested)
    gpu_texture_request_format_support_report();
}
#endif
