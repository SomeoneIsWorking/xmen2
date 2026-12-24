/* gpu_frame_epoch.cpp -- the frame command buffer's acquisition and epoch; see
   gpu_internal.h. */
#ifdef X2_WITH_SDL
#include "gpu_internal.h"
#include "gpu_multisample.h"

/* Frame command buffers acquired. */
static uint64_t g_frame_epoch;

int gpu_frame_command_acquire(void) {
  g_cmd = SDL_AcquireGPUCommandBuffer(g_gpu);
  if (!g_cmd)
    return 0;
  g_frame_epoch++;
  x2::gpu::gpu_multisample_frame_begin();
  return 1;
}

uint64_t gpu_frame_epoch(void) { return g_frame_epoch; }

uint64_t gpu_frame_epoch_closed(void) {
  return g_cmd ? g_frame_epoch - 1u : g_frame_epoch;
}
#endif
