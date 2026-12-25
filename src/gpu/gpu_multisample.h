#pragma once

/*
 * Anti-aliasing: the scene is drawn into a target with several samples per
 * pixel and averaged into the ordinary scene when its pass ends. This owns the
 * number of samples and the two targets; gpu_pipeline.cpp bakes the number
 * into every pipeline. The shadow map and the overlays drawn over the finished
 * scene have one sample.
 */
#ifdef X2_WITH_SDL
#include <SDL3/SDL.h>
#endif

namespace x2::gpu {

/* The most samples no higher than `wanted` that this device can draw the scene
   with; 0 is off. `wanted` itself while there is no device to ask. */
unsigned gpu_multisample_supported(unsigned wanted);

/* What the scene is drawn with from the next frame on; 0 is off. With
   `every_sample` each sample is coloured by itself, which smooths what is
   painted in a texture too and costs that many times the pixel work. */
void gpu_multisample_configure(unsigned samples, bool every_sample);

/* Whether this build can colour every sample; the browser's cannot. */
constexpr bool gpu_multisample_every_sample_offered() {
#ifdef __EMSCRIPTEN__
  return false;
#else
  return true;
#endif
}

#ifdef X2_WITH_SDL

/* A frame is about to be recorded: what was configured since the last one
   takes effect, and the pipelines made for another number go. */
void gpu_multisample_frame_begin(void);

/* What this frame's pipelines and scene pass have, for SDL and as the number of
   samples in a pixel (1, 2, 4 or 8). */
SDL_GPUSampleCount gpu_multisample_count(void);
uint32_t gpu_multisample_per_pixel(void);
/* Whether this frame's pipelines colour every sample. */
bool gpu_multisample_every_sample();

/* Points the scene pass at the sampled targets, with `color` averaged into the
   texture it named. Leaves both alone with anti-aliasing off. 0 when the
   targets could not be made, which is reported and turns it off from the next
   frame on. */
int gpu_multisample_attach(SDL_GPUColorTargetInfo *color,
                           SDL_GPUDepthStencilTargetInfo *depth, uint32_t width,
                           uint32_t height);

void gpu_multisample_shutdown(void);

#endif

} // namespace x2::gpu
