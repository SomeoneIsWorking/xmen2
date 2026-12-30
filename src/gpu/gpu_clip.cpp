#include "gpu_clip.h"

#include "../diagnostics/last_seconds.hpp"
#include "../native/x2_log.h"
#include "aspect_fit.h"

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <span>

namespace x2::gpu {

namespace {

using x2::diagnostics::LastSeconds;

constexpr double kPeriod = 1.0 / LastSeconds::kRate;

double now_seconds() { return static_cast<double>(SDL_GetTicksNS()) * 1e-9; }

/* One picture on its way from the GPU. */
struct Shot {
  SDL_GPUTexture *texture = nullptr;
  SDL_GPUTransferBuffer *transfer = nullptr;
  SDL_GPUFence *fence = nullptr;
  uint32_t width = 0;
  uint32_t height = 0;
  double at = 0;
};

class ClipFeed {
public:
  void frame(SDL_GPUDevice *device, SDL_GPUTexture *scene, uint32_t width,
             uint32_t height) {
    collect(device);
    const double now = now_seconds();
    if (now < next_) {
      return;
    }
    Shot &shot = shots_[at_];
    if (shot.fence || !fit(device, shot, width, height)) {
      return;
    }
    /* On the beat where the game keeps up, from here where it did not. */
    next_ = now - next_ < kPeriod ? next_ + kPeriod : now + kPeriod;
    if (take(device, shot, scene, width, height)) {
      shot.at = now;
      at_ = (at_ + 1) % shots_.size();
    }
  }

  void shutdown(SDL_GPUDevice *device) {
    for (Shot &shot : shots_) {
      if (shot.fence) {
        SDL_WaitForGPUFences(device, true, &shot.fence, 1);
        SDL_ReleaseGPUFence(device, shot.fence);
      }
      release(device, shot);
      shot = {};
    }
    at_ = 0;
  }

private:
  /* Hands over what has arrived, the oldest first. */
  void collect(SDL_GPUDevice *device) {
    for (std::size_t back = 0; back < shots_.size(); ++back) {
      Shot &shot = shots_[(at_ + back) % shots_.size()];
      if (!shot.fence) {
        continue;
      }
      if (!SDL_QueryGPUFence(device, shot.fence)) {
        return;
      }
      SDL_ReleaseGPUFence(device, shot.fence);
      shot.fence = nullptr;
      const void *pixels =
          SDL_MapGPUTransferBuffer(device, shot.transfer, false);
      if (!pixels) {
        continue;
      }
      x2::diagnostics::last_seconds().picture(
          {static_cast<const std::uint8_t *>(pixels), bytes(shot)},
          static_cast<int>(shot.width), static_cast<int>(shot.height), shot.at);
      SDL_UnmapGPUTransferBuffer(device, shot.transfer);
    }
  }

  static std::size_t bytes(const Shot &shot) {
    return std::size_t{shot.width} * shot.height * 4u;
  }

  /* The shot's texture and buffer, made for the shape of the scene. */
  bool fit(SDL_GPUDevice *device, Shot &shot, uint32_t width, uint32_t height) {
    x2::presentation::AspectRect box;
    if (failed_ ||
        !x2::presentation::aspect_fit(LastSeconds::kWidth, LastSeconds::kHeight,
                                      width, height, &box)) {
      return false;
    }
    const auto w = static_cast<uint32_t>(box.width);
    const auto h = static_cast<uint32_t>(box.height);
    if (shot.texture && shot.width == w && shot.height == h) {
      return true;
    }
    release(device, shot);
    shot = {.width = w, .height = h};
    SDL_GPUTextureCreateInfo texture{};
    texture.type = SDL_GPU_TEXTURETYPE_2D;
    texture.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
    texture.usage =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture.width = w;
    texture.height = h;
    texture.layer_count_or_depth = 1;
    texture.num_levels = 1;
    SDL_GPUTransferBufferCreateInfo buffer{};
    buffer.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    buffer.size = static_cast<Uint32>(bytes(shot));
    shot.texture = SDL_CreateGPUTexture(device, &texture);
    shot.transfer = SDL_CreateGPUTransferBuffer(device, &buffer);
    if (shot.texture && shot.transfer) {
      return true;
    }
    x2_log_error("gpu: bug reports go without a recording: %s\n",
                 SDL_GetError());
    release(device, shot);
    shot = {};
    failed_ = true;
    return false;
  }

  static bool take(SDL_GPUDevice *device, Shot &shot, SDL_GPUTexture *scene,
                   uint32_t width, uint32_t height) {
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    if (!command) {
      return false;
    }
    SDL_GPUBlitInfo blit{};
    blit.source.texture = scene;
    blit.source.w = width;
    blit.source.h = height;
    blit.destination.texture = shot.texture;
    blit.destination.w = shot.width;
    blit.destination.h = shot.height;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(command, &blit);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    if (!copy) {
      SDL_CancelGPUCommandBuffer(command);
      return false;
    }
    SDL_GPUTextureRegion from{};
    from.texture = shot.texture;
    from.w = shot.width;
    from.h = shot.height;
    from.d = 1;
    SDL_GPUTextureTransferInfo to{};
    to.transfer_buffer = shot.transfer;
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    shot.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    return shot.fence != nullptr;
  }

  static void release(SDL_GPUDevice *device, const Shot &shot) {
    if (shot.texture) {
      SDL_ReleaseGPUTexture(device, shot.texture);
    }
    if (shot.transfer) {
      SDL_ReleaseGPUTransferBuffer(device, shot.transfer);
    }
  }

  std::array<Shot, 3> shots_;
  std::size_t at_ = 0; /* the next to take, and the oldest under way */
  double next_ = 0;
  bool failed_ = false;
};

ClipFeed g_feed;

} // namespace

void gpu_clip_frame(SDL_GPUDevice *device, SDL_GPUTexture *scene,
                    uint32_t width, uint32_t height) {
  if (LastSeconds::kKept && device && scene) {
    g_feed.frame(device, scene, width, height);
  }
}

void gpu_clip_shutdown(SDL_GPUDevice *device) {
  if (device) {
    g_feed.shutdown(device);
  }
}

} // namespace x2::gpu
