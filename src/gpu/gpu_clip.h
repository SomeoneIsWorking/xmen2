/* Small pictures of the presented scene for the last seconds a bug report
   carries (src/diagnostics/last_seconds.hpp). The GPU scales the scene and
   copies it out in a command buffer of its own; a later frame collects it, so
   no frame waits. A GPU that is behind costs pictures. */
#pragma once

#include <cstdint>

struct SDL_GPUDevice;
struct SDL_GPUTexture;

namespace x2::gpu {

/* After a frame was submitted: `scene` is what it showed, under the overlays.
   It must be a texture of the port's own, not the window's. */
void gpu_clip_frame(SDL_GPUDevice *device, SDL_GPUTexture *scene,
                    uint32_t width, uint32_t height);
void gpu_clip_shutdown(SDL_GPUDevice *device);

} // namespace x2::gpu
