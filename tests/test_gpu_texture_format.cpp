/* Each format the port expands must keep the picture's own colours: a wrong
   channel order or transparency shows on every texture stored that way. */
#include "gpu_texture_format.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

static int failures;

static void expect(GpuFormat format, const uint8_t *stored, uint8_t blue,
                   uint8_t green, uint8_t red, uint8_t alpha) {
  const uint8_t want[4] = {blue, green, red, alpha};
  uint8_t got[4] = {};
  x2::gpu::gpu_texture_expand(format, stored, got, 1);
  if (memcmp(got, want, sizeof want) != 0) {
    fprintf(stderr, "FAIL %s: got B%u G%u R%u A%u, want B%u G%u R%u A%u\n",
            x2::gpu::gpu_texture_format_name(format), got[0], got[1], got[2],
            got[3], blue, green, red, alpha);
    failures++;
  }
}

static void expect16(GpuFormat format, unsigned pixel, uint8_t blue,
                     uint8_t green, uint8_t red, uint8_t alpha) {
  const uint8_t stored[2] = {(uint8_t)pixel, (uint8_t)(pixel >> 8)};
  expect(format, stored, blue, green, red, alpha);
}

int main() {
  const uint8_t bgr[3] = {0x10, 0x20, 0x30};
  expect(GPU_FMT_BGR8, bgr, 0x10, 0x20, 0x30, 255);
  expect16(GPU_FMT_A1R5G5B5, 0xFC00, 0, 0, 255, 255);
  expect16(GPU_FMT_A1R5G5B5, 0x03E0, 0, 255, 0, 0);
  expect16(GPU_FMT_X1R5G5B5, 0x001F, 255, 0, 0, 255);
  expect16(GPU_FMT_R5G6B5, 0x07E0, 0, 255, 0, 255);
  expect16(GPU_FMT_A4R4G4B4, 0x8F00, 0, 0, 255, 136);
  const uint8_t half = 128;
  expect(GPU_FMT_A8, &half, 0, 0, 0, 128);
  if (x2::gpu::gpu_texture_level_bytes(GPU_FMT_BGR8, 3, 2) != 24u ||
      x2::gpu::gpu_texture_level_bytes(GPU_FMT_BC1, 5, 4) != 16u ||
      x2::gpu::gpu_texture_level_bytes(GPU_FMT_BC3, 5, 5) != 64u) {
    fprintf(stderr, "FAIL a level's bytes on the GPU\n");
    failures++;
  }
  if (!failures)
    puts("gpu_texture_format: ok");
  return failures != 0;
}
