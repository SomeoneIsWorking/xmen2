/* See gpu_readback.h. */
#include "gpu_readback.h"

#include "../native/x2_log.h"

#include <string.h>

namespace x2::gpu {

/* Kept between reads: a run that photographs every frame made and released
   one per frame, and SDL returned none of that memory to the driver. */
static SDL_GPUTransferBuffer *g_buffer;
static uint32_t g_buffer_bytes;

void gpu_readback_shutdown(SDL_GPUDevice *device) {
  if (device && g_buffer)
    SDL_ReleaseGPUTransferBuffer(device, g_buffer);
  g_buffer = NULL;
  g_buffer_bytes = 0;
}

static SDL_GPUTransferBuffer *buffer_of(SDL_GPUDevice *device, uint32_t bytes) {
  SDL_GPUTransferBufferCreateInfo tci;

  if (g_buffer && g_buffer_bytes == bytes)
    return g_buffer;
  gpu_readback_shutdown(device);
  memset(&tci, 0, sizeof tci);
  tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
  tci.size = bytes;
  g_buffer = SDL_CreateGPUTransferBuffer(device, &tci);
  if (g_buffer)
    g_buffer_bytes = bytes;
  return g_buffer;
}

int gpu_readback_texture_rgba(SDL_GPUDevice *device, SDL_GPUTexture *texture,
                              uint32_t width, uint32_t height, void *out,
                              uint32_t out_bytes) {
  SDL_GPUCommandBuffer *cmd;
  SDL_GPUTextureRegion src;
  SDL_GPUTextureTransferInfo dst;
  SDL_GPUTransferBuffer *tb;
  SDL_GPUCopyPass *cp;
  SDL_GPUFence *fence;
  uint32_t need;
  void *p;

  if (!device || !texture || !out) {
    x2_log_error("gpu readback: called without a device, texture, or "
                 "destination.\n");
    return 0;
  }
  if (!width || height > UINT32_MAX / 4u / width)
    return 0;
  need = width * height * 4u;
  if (out_bytes < need) {
    x2_log_error("gpu readback: the readback needs %u bytes, was given %u.\n",
                 need, out_bytes);
    return 0;
  }
  tb = buffer_of(device, need);
  if (!tb) {
    x2_log_error("gpu readback: %s\n", SDL_GetError());
    return 0;
  }
  cmd = SDL_AcquireGPUCommandBuffer(device);
  if (!cmd) {
    x2_log_error("gpu readback: no command buffer: %s\n", SDL_GetError());
    return 0;
  }
  cp = SDL_BeginGPUCopyPass(cmd);
  memset(&src, 0, sizeof src);
  memset(&dst, 0, sizeof dst);
  src.texture = texture;
  src.w = width;
  src.h = height;
  src.d = 1;
  dst.transfer_buffer = tb;
  SDL_DownloadFromGPUTexture(cp, &src, &dst);
  SDL_EndGPUCopyPass(cp);
  fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
  if (fence) {
    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
  }
  p = SDL_MapGPUTransferBuffer(device, tb, false);
  if (!p) {
    x2_log_error("gpu readback: mapping the readback failed: %s\n",
                 SDL_GetError());
    return 0;
  }
  memcpy(out, p, need);
  SDL_UnmapGPUTransferBuffer(device, tb);
  return 1;
}

} // namespace x2::gpu
