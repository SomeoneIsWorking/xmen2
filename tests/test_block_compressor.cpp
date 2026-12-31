/* Two blocks compressed, against the bytes the game's own compressor gives for
   them on an empty x87 stack. Other bytes are wrong colours in the smaller
   sizes of a picture, seen on the metal of the menus and the hero wheel. */
#include "block_compressor.hpp"

#include <cstdio>
#include <cstring>

using namespace x2::native;

namespace {

using Block = std::array<std::uint8_t, 16>;

int failures;

void check(const char *what, const Block &made, const Block &wanted,
           std::size_t bytes) {
  const bool same = std::memcmp(made.data(), wanted.data(), bytes) == 0;
  std::printf("  %s  %s\n", same ? "pass" : "FAIL", what);
  if (!same) {
    for (std::size_t i = 0; i < bytes; ++i) {
      std::printf("    byte %zu is 0x%02x, wanted 0x%02x\n", i, made[i],
                  wanted[i]);
    }
    ++failures;
  }
}

} // namespace

int main() {
  BlockPixels grey;
  BlockPixels fading;
  for (int i = 0; i < 16; ++i) {
    const float shade = static_cast<float>(60 + 9 * i) / 255.0f;
    grey[i] = {shade, shade, shade, 1.0f};
    fading[i] = {shade, 0.25f, 1.0f - shade, static_cast<float>(i) / 15.0f};
  }

  Block made{};
  compress_dxt1(grey, made.data());
  check("grey, DXT1", made, {0xb6, 0xb5, 0x28, 0x42, 0xd5, 0xff, 0x2a, 0x02},
        8);
  compress_dxt3(grey, made.data());
  check("grey, DXT3", made,
        {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xb6, 0xb5, 0x28, 0x42,
         0xd5, 0xff, 0x2a, 0x02},
        16);
  compress_dxt5(grey, made.data());
  check("grey, DXT5", made,
        {0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb6, 0xb5, 0x28, 0x42,
         0xd5, 0xff, 0x2a, 0x02},
        16);
  compress_dxt1(fading, made.data());
  check("a cut-out edge, DXT1", made,
        {0x16, 0x4a, 0x09, 0xb2, 0xff, 0xff, 0x9a, 0x55}, 8);
  compress_dxt3(fading, made.data());
  check("a fading edge, DXT3", made,
        {0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe, 0x08, 0xba, 0x17, 0x42,
         0xd5, 0xff, 0xab, 0x00},
        16);
  return failures == 0 ? 0 : 1;
}
