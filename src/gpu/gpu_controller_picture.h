/* A make's controller picture (tools/render_prompt_glyphs.py) as a GPU texture
   with its mip levels. */
#pragma once

#include "gpu_draw.h"

#include <cstdint>
#include <vector>

namespace x2::gpu {

/* An RGBA image half as wide and high, each texel the average of four with
   their colour weighted by alpha, so an edge keeps its own colour. */
std::vector<std::uint8_t> half_image(const std::vector<std::uint8_t> &rgba,
                                     std::uint32_t width, std::uint32_t height);

/* The sheet of PadMake `make`; 0, with the reason logged, when the resource is missing or not the sheet
   this build's pieces were cut for. */
GpuTexture gpu_controller_picture_create(unsigned make);

} // namespace x2::gpu
