/*
 * d3d8_index_max: the largest index of a range, remembered by the upload
 * serial of the buffer holding it. A repeat under the same serial is answered
 * without reading the indices (unless another range took its slot since); a new
 * serial, another range, or serial 0 reads them again.
 *
 * d3d8_draw_range_ok: a draw whose counts and offsets come from a game taken
 * over by a hostile peer is refused, also where 32 bits would wrap to a range
 * that looks inside the buffer.
 */
#include "d3d8_draw_range.h"
#include "d3d8_types.h"
#include "guest_memory.h"

#include <stdio.h>

#include <initializer_list>

/* d3d8_draw_range.cpp's other dependencies. */
uintptr_t g_guest_memory_base;
uint64_t gpu_buffer_serial(GpuBuffer b) {
  (void)b;
  return 0;
}

static int failures;

static void expect(const char *what, uint32_t got, uint32_t want) {
  if (got != want) {
    fprintf(stderr, "FAIL %s: got %u, want %u\n", what, got, want);
    failures++;
  }
}

static const uint16_t indices16[6] = {0, 1, 2, 2, 1, 3};

/* Four vertices of 16 bytes and six indices: exactly one quad. */
static D3D8DrawRequest quad(bool indexed) {
  D3D8DrawRequest req = {};
  req.primitive_type = D3DPT_TRIANGLELIST;
  req.primitive_count = indexed ? 2 : 1;
  req.vertex_bytes = 64;
  if (indexed) {
    req.index_buffer = 1;
    req.index_guest_bytes = guest_memory_address(indices16);
    req.index_bytes = sizeof indices16;
  }
  return req;
}

static void draw_ranges() {
  using x2::d3d8::d3d8_draw_range_ok;
  g_guest_memory_base = (uintptr_t)indices16 & ~(uintptr_t)UINT32_MAX;

  D3D8DrawRequest req = quad(true);
  expect("the quad draws", d3d8_draw_range_ok(&req, 16), 1u);
  req.first_index = 1;
  expect("one index past the buffer", d3d8_draw_range_ok(&req, 16), 0u);
  req.first_index = 0u - 3u;
  expect("a first index that wraps", d3d8_draw_range_ok(&req, 16), 0u);
  req.first_index = 1;
  expect("bad indices with no stride", d3d8_draw_range_ok(&req, 0), 0u);
  req = quad(true);
  req.base_vertex = 1;
  expect("a base vertex past the stream", d3d8_draw_range_ok(&req, 16), 0u);
  req.base_vertex = 0u - 4u;
  expect("a base vertex that wraps", d3d8_draw_range_ok(&req, 16), 0u);

  req = quad(false);
  expect("three of four vertices", d3d8_draw_range_ok(&req, 16), 1u);
  req.first_vertex = 0u - 3u;
  expect("a first vertex that wraps", d3d8_draw_range_ok(&req, 16), 0u);
  for (const uint32_t type :
       {D3DPT_LINELIST, D3DPT_LINESTRIP, D3DPT_TRIANGLELIST,
        D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLEFAN}) {
    for (const uint32_t count :
         {0x55555556u, 0x80000000u, 0xFFFFFFFEu, 0xFFFFFFFFu}) {
      req = quad(false);
      req.primitive_type = type;
      req.primitive_count = count;
      expect("a count that wraps", d3d8_draw_range_ok(&req, 16), 0u);
    }
  }
}

int main(void) {
  draw_ranges();
  uint16_t small[6] = {3, 9, 2, 7, 1, 4};
  const uint32_t wide[3] = {70000u, 5u, 123456u};

  expect("16-bit, the whole range",
         x2::d3d8::d3d8_index_max(1u, small, 0, 0, 6), 9u);
  small[1] = 0;
  expect("the same upload is answered without reading",
         x2::d3d8::d3d8_index_max(1u, small, 0, 0, 6), 9u);
  expect("a new upload is read again",
         x2::d3d8::d3d8_index_max(3u, small, 0, 0, 6), 7u);
  expect("another range of that upload is read",
         x2::d3d8::d3d8_index_max(3u, small, 0, 4, 2), 4u);
  /* Uploads that share serial 1's slot must not take its answer: 20000
     serials over 4096 slots put several in it. */
  for (uint32_t serial = 4; serial < 20000u; serial++) {
    if (x2::d3d8::d3d8_index_max(serial, small, 0, 0, 6) != 7u) {
      expect("an upload sharing a slot is read", 9u, 7u);
      break;
    }
  }
  expect("32-bit indices above 16 bits",
         x2::d3d8::d3d8_index_max(2u, wide, 1, 0, 3), 123456u);

  small[5] = 11;
  expect("serial 0 always reads", x2::d3d8::d3d8_index_max(0u, small, 0, 0, 6),
         11u);
  small[5] = 1;
  expect("serial 0 reads again", x2::d3d8::d3d8_index_max(0u, small, 0, 0, 6),
         7u);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("d3d8_index_max: ok\n");
  return 0;
}
