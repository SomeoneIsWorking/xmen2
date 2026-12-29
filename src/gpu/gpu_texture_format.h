#pragma once

#include "gpu_draw.h"

#include <cstdint>

#ifdef X2_WITH_SDL
#include <SDL3/SDL.h>
#endif

namespace x2::gpu {

/* Bytes a pixel of `format` takes as the game stores it, for the formats an
   upload expands to BGRA8 because no GPU format is sure to match; 0 for one
   that is uploaded as it is. */
uint32_t gpu_texture_expanded_from(GpuFormat format);

/* `pixels` of such a format, as BGRA8. */
void gpu_texture_expand(GpuFormat format, const uint8_t *source,
                        uint8_t *destination, uint32_t pixels);

/* The format's name for a report: "BC1/DXT1", not an enum value. */
const char *gpu_texture_format_name(GpuFormat format);

/* Bytes in one mip level of `width` x `height`, as the GPU stores it: an
   expanded format takes four bytes per pixel. 0 for an unknown format. */
uint32_t gpu_texture_level_bytes(GpuFormat format, uint32_t width,
                                 uint32_t height);

#ifdef X2_WITH_SDL
/* The SDL_GPU format a GpuFormat is sampled as; INVALID for none. */
SDL_GPUTextureFormat gpu_texture_sdl_format(GpuFormat format);
#endif

} // namespace x2::gpu
