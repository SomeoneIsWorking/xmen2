/* d3d8_texture_layout.h -- how many bytes a texture's levels take, and which
   sizes are a texture at all. The sizes come from the guest. */
#pragma once

#include <cstdint>

namespace x2::d3d8 {

/* Bytes for one mip level, and 0 if the format's size cannot be computed. */
uint32_t d3d8_level_bytes(uint32_t format, uint32_t w, uint32_t h);

/* Bytes from one row, or row of blocks, to the next. */
uint32_t d3d8_row_pitch(uint32_t format, uint32_t w);

/* One face's levels. No levels: the size is no texture's, and none of the
   products a caller forms from it may be trusted. */
struct D3D8MipChain {
  uint32_t levels = 0;
  uint32_t bytes = 0; /* `faces` times this fits 32 bits */
};

/* `levels` 0 means the full chain, as in D3D8. */
D3D8MipChain d3d8_mip_chain(uint32_t format, uint32_t w, uint32_t h,
                            uint32_t levels, uint32_t faces);

} // namespace x2::d3d8
