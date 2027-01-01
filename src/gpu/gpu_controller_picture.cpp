#include "gpu_controller_picture.h"

#include "gpu_png_sheet.h"
#include "prompt_glyph_atlas.h"

#include <cstddef>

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

GpuTexture gpu_controller_picture_create(unsigned make) {
#ifdef X2_WITH_SDL
  static constexpr const char *kSheets[X2_BUTTON_MAKES] = X2_PICTURE_SHEETS;
  std::vector<std::uint8_t> level =
      gpu_png_sheet(kSheets[make], X2_PICTURE_SHEET_W, X2_PICTURE_SHEET_H);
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
