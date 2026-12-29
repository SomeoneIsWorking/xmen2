#include "d3d8_texture_layout.h"

#include "d3d8_surface.h"
#include "d3d8_types.h"

namespace x2::d3d8 {

uint32_t d3d8_level_bytes(uint32_t fmt, uint32_t w, uint32_t h) {
  uint32_t blocks;
  switch (fmt) {
  case D3DFMT_R8G8B8:
    return w * h * 3u;
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
    return w * h * 4u;
  case D3DFMT_R5G6B5:
  case D3DFMT_X1R5G5B5:
  case D3DFMT_A1R5G5B5:
  case D3DFMT_A4R4G4B4:
    return w * h * 2u;
  case D3DFMT_A8:
    return w * h;
  case D3DFMT_DXT1:
    blocks = ((w + 3u) / 4u) * ((h + 3u) / 4u);
    return blocks * 8u;
  case D3DFMT_DXT2:
  case D3DFMT_DXT3:
  case D3DFMT_DXT4:
  case D3DFMT_DXT5:
    blocks = ((w + 3u) / 4u) * ((h + 3u) / 4u);
    return blocks * 16u;
  default:
    return 0;
  }
}

uint32_t d3d8_row_pitch(uint32_t fmt, uint32_t w) {
  switch (fmt) {
  case D3DFMT_R8G8B8:
    return w * 3u;
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
    return w * 4u;
  case D3DFMT_R5G6B5:
  case D3DFMT_X1R5G5B5:
  case D3DFMT_A1R5G5B5:
  case D3DFMT_A4R4G4B4:
    return w * 2u;
  case D3DFMT_A8:
    return w;
  case D3DFMT_DXT1:
    return ((w + 3u) / 4u) * 8u;
  case D3DFMT_DXT2:
  case D3DFMT_DXT3:
  case D3DFMT_DXT4:
  case D3DFMT_DXT5:
    return ((w + 3u) / 4u) * 16u;
  default:
    return 0;
  }
}

D3D8MipChain d3d8_mip_chain(uint32_t format, uint32_t w, uint32_t h,
                            uint32_t levels, uint32_t faces) {
  if (!w || !h || w > D3D8_DIMENSION_MAX || h > D3D8_DIMENSION_MAX)
    return {};
  uint32_t full = 1;
  while ((w >> full) || (h >> full))
    full++;
  if (levels > full)
    return {};
  const uint32_t count = levels ? levels : full;
  uint64_t bytes = 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t lw = w >> i, lh = h >> i;
    const uint32_t level = d3d8_level_bytes(format, lw ? lw : 1, lh ? lh : 1);
    if (!level)
      return {};
    bytes += level;
  }
  if (bytes * faces > UINT32_MAX)
    return {};
  return {count, (uint32_t)bytes};
}

} // namespace x2::d3d8
