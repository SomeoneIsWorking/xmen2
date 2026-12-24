#pragma once

/*
 * The player's brightness (video.brightness): the finished picture goes through
 * a power curve before it is shown. At kBrightnessDefault there is no pass and
 * the picture is the game's own. The port's overlays are drawn after it.
 */
#include "settings.h"

#include <cstdint>

struct SDL_GPUCommandBuffer;
struct SDL_GPUTexture;

namespace x2::gpu {

/* In percent, kBrightnessMin to kBrightnessMax, from the next frame on. */
void gpu_brightness_configure(unsigned percent);

/* `picture`, a BGRA8 texture that can be sampled, through the curve: another
   texture of its size that lasts until the next call, or `picture` itself at
   the default and when the pass could not be made, which is reported once. */
SDL_GPUTexture *gpu_brightness_apply(SDL_GPUCommandBuffer *command,
                                     SDL_GPUTexture *picture, uint32_t width,
                                     uint32_t height);
/* The same, with the result put back into `picture`. */
void gpu_brightness_apply_in_place(SDL_GPUCommandBuffer *command,
                                   SDL_GPUTexture *picture, uint32_t width,
                                   uint32_t height);

void gpu_brightness_shutdown();

} // namespace x2::gpu
