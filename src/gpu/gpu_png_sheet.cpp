#include "gpu_png_sheet.h"

#include "../native/x2_log.h"
#include "../ui/ui_resources.h"

#ifdef X2_WITH_SDL
#include <SDL3/SDL_surface.h>
#endif

#include <cstddef>
#include <cstring>

namespace x2::gpu {

std::vector<std::uint8_t> gpu_png_sheet(const char *name, std::uint32_t width,
                                        std::uint32_t height) {
  std::vector<std::uint8_t> out;
#ifdef X2_WITH_SDL
  const x2::ui::UiResource sheet = x2::ui::ui_resource(name);
  SDL_Surface *file =
      SDL_LoadPNG_IO(SDL_IOFromConstMem(sheet.data, sheet.size), true);
  SDL_Surface *image = file != nullptr
                           ? SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32)
                           : nullptr;
  if (image == nullptr) {
    x2_log_error("picture sheet %s: %s\n", name, SDL_GetError());
  } else if (image->w != static_cast<int>(width) ||
             image->h != static_cast<int>(height)) {
    x2_log_error("picture sheet %s is %dx%d, not this build's %ux%u\n", name,
                 image->w, image->h, width, height);
  } else {
    const std::size_t row = std::size_t{4u} * width;
    out.resize(row * height);
    for (std::size_t y = 0; y < height; ++y) {
      std::memcpy(&out[y * row],
                  static_cast<const std::uint8_t *>(image->pixels) +
                      y * static_cast<std::size_t>(image->pitch),
                  row);
    }
  }
  SDL_DestroySurface(image);
  SDL_DestroySurface(file);
#else
  (void)name;
  (void)width;
  (void)height;
#endif
  return out;
}

} // namespace x2::gpu
