/* A sheet of pictures built into the program as a PNG. */
#pragma once

#include <cstdint>
#include <vector>

namespace x2::gpu {

/* The RGBA bytes of the UI resource `name`, top row first; empty, and said in
   the log, when it is not a picture of this size. */
std::vector<std::uint8_t> gpu_png_sheet(const char *name, std::uint32_t width,
                                        std::uint32_t height);

} // namespace x2::gpu
