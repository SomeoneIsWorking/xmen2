#include "gpu_controller_picture.h"

#include "../native/x2_log.h"
#include "../ui/ui_resources.h"
#include "prompt_glyph_atlas.h"

#ifdef X2_WITH_SDL
#include <SDL3/SDL_surface.h>
#endif

#include <cstddef>
#include <cstring>

namespace x2::gpu {

std::vector<std::uint8_t> half_image(const std::vector<std::uint8_t> &rgba,
                                     std::uint32_t width,
                                     std::uint32_t height) {
  const std::uint32_t across = width / 2u;
  const std::uint32_t down = height / 2u;
  std::vector<std::uint8_t> out(std::size_t{4u} * across * down);
  for (std::uint32_t y = 0; y < down; ++y) {
    for (std::uint32_t x = 0; x < across; ++x) {
      std::uint32_t sum[4]{};
      for (std::uint32_t i = 0; i < 4u; ++i) {
        const std::uint8_t *from =
            &rgba[std::size_t{4u} *
                  ((2u * y + i / 2u) * std::size_t{width} + 2u * x + i % 2u)];
        for (int c = 0; c < 3; ++c) {
          sum[c] += std::uint32_t{from[c]} * from[3];
        }
        sum[3] += from[3];
      }
      std::uint8_t *to = &out[std::size_t{4u} * (std::size_t{y} * across + x)];
      for (int c = 0; c < 3 && sum[3] != 0u; ++c) {
        to[c] = static_cast<std::uint8_t>((sum[c] + sum[3] / 2u) / sum[3]);
      }
      to[3] = static_cast<std::uint8_t>((sum[3] + 2u) / 4u);
    }
  }
  return out;
}

#ifdef X2_WITH_SDL
namespace {

std::vector<std::uint8_t> read_sheet(const char *name) {
  std::vector<std::uint8_t> out;
  const x2::ui::UiResource sheet = x2::ui::ui_resource(name);
  SDL_Surface *file =
      SDL_LoadPNG_IO(SDL_IOFromConstMem(sheet.data, sheet.size), true);
  SDL_Surface *image = file != nullptr
                           ? SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32)
                           : nullptr;
  if (image == nullptr) {
    x2_log_error("controller picture: %s: %s\n", name, SDL_GetError());
  } else if (image->w != static_cast<int>(X2_PICTURE_SHEET_W) ||
             image->h != static_cast<int>(X2_PICTURE_SHEET_H)) {
    x2_log_error("controller picture: %s is %dx%d, not this build's %ux%u\n",
                 name, image->w, image->h, X2_PICTURE_SHEET_W,
                 X2_PICTURE_SHEET_H);
  } else {
    const std::size_t row = std::size_t{4u} * X2_PICTURE_SHEET_W;
    out.resize(row * X2_PICTURE_SHEET_H);
    for (std::size_t y = 0; y < X2_PICTURE_SHEET_H; ++y) {
      std::memcpy(&out[y * row],
                  static_cast<const std::uint8_t *>(image->pixels) +
                      y * static_cast<std::size_t>(image->pitch),
                  row);
    }
  }
  SDL_DestroySurface(image);
  SDL_DestroySurface(file);
  return out;
}

} // namespace
#endif

GpuTexture gpu_controller_picture_create() {
#ifdef X2_WITH_SDL
  std::vector<std::uint8_t> level = read_sheet("controller_picture.png");
  if (level.empty()) {
    return 0;
  }
  const GpuTexture texture =
      gpu_texture_create(X2_PICTURE_SHEET_W, X2_PICTURE_SHEET_H, GPU_FMT_RGBA8,
                         X2_PICTURE_SHEET_LEVELS);
  std::uint32_t width = X2_PICTURE_SHEET_W;
  std::uint32_t height = X2_PICTURE_SHEET_H;
  for (std::uint32_t n = 0; texture && n < X2_PICTURE_SHEET_LEVELS; ++n) {
    if (n != 0u) {
      level = half_image(level, width, height);
      width /= 2u;
      height /= 2u;
    }
    if (!gpu_texture_upload(texture, n, level.data(),
                            static_cast<std::uint32_t>(level.size()))) {
      gpu_texture_destroy(texture);
      return 0;
    }
  }
  return texture;
#else
  return 0;
#endif
}

} // namespace x2::gpu
