/* d3d8_mip_chain: the sizes of real textures, and none for sizes only a game
   taken over by a hostile peer asks for, where 32 bits come out small. */
#include "d3d8_texture_layout.h"
#include "d3d8_types.h"

#include <stdio.h>

static int failures;

static void expect(uint32_t format, uint32_t w, uint32_t h, uint32_t levels,
                   uint32_t faces, uint32_t want_levels, uint32_t want_bytes) {
  const x2::d3d8::D3D8MipChain got =
      x2::d3d8::d3d8_mip_chain(format, w, h, levels, faces);
  if (got.levels != want_levels || got.bytes != want_bytes) {
    fprintf(stderr,
            "FAIL %ux%u, %u level(s), %u face(s): got %u level(s) of %u "
            "byte(s), want %u of %u\n",
            w, h, levels, faces, got.levels, got.bytes, want_levels,
            want_bytes);
    failures++;
  }
}

int main(void) {
  expect(D3DFMT_A8R8G8B8, 256, 256, 1, 1, 1, 262144);
  expect(D3DFMT_A8R8G8B8, 4, 2, 0, 1, 3, (8 + 2 + 1) * 4);
  expect(D3DFMT_DXT1, 8, 8, 0, 6, 4, 32 + 8 + 8 + 8);
  /* A modded hero's costume. */
  expect(D3DFMT_A1R5G5B5, 256, 256, 1, 1, 1, 131072);
  expect(D3DFMT_A8R8G8B8, 16384, 16384, 1, 1, 1, 1u << 30);

  expect(D3DFMT_A8R8G8B8, 16384, 16384, 1, 6, 0, 0); /* six faces: 6 GB */
  expect(D3DFMT_A8R8G8B8, 0x10000, 0x10000, 1, 1, 0, 0);
  expect(D3DFMT_A8R8G8B8, 0x40000001, 1, 1, 1, 0, 0);
  expect(D3DFMT_DXT5, 0xFFFFFFFF, 4, 1, 1, 0, 0);
  expect(D3DFMT_A8R8G8B8, 4, 4, 4, 1, 0, 0);
  expect(D3DFMT_A8R8G8B8, 4, 4, 0xFFFFFFFF, 1, 0, 0);
  expect(D3DFMT_A8R8G8B8, 0, 4, 1, 1, 0, 0);
  if (!failures)
    printf("d3d8_texture_layout: ok\n");
  return failures != 0;
}
