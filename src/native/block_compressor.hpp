#ifndef X2_BLOCK_COMPRESSOR_HPP
#define X2_BLOCK_COMPRESSOR_HPP

#include <array>
#include <cstdint>

/* One 4x4 block of a picture in the DXT formats, as the D3DX inside
   libIGGfx.dll compresses it: the same search for the two end colours, the
   same weights and the same spreading of each pixel's error over its
   neighbours. */
namespace x2::native {

/* Red, green, blue and alpha from 0 to 1, left to right and down. */
using BlockPixels = std::array<std::array<float, 4>, 16>;

/* 8 bytes; a pixel under half alpha becomes transparent. */
void compress_dxt1(const BlockPixels &pixels, std::uint8_t *out);
/* 16 bytes, four bits of alpha for each pixel. */
void compress_dxt3(const BlockPixels &pixels, std::uint8_t *out);
/* 16 bytes, alpha between two values of the block's own. */
void compress_dxt5(const BlockPixels &pixels, std::uint8_t *out);

} // namespace x2::native

#endif
