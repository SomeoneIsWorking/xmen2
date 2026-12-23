/*
 * d3d8_draw_range.h -- does a draw read outside the vertex stream bound to
 * it? See d3d8_draw_range.cpp for why the check exists and what it refuses.
 */
#pragma once

#include "d3d8_drawcall.h"

#include <cstdint>

namespace x2::d3d8 {

/* The most primitives one draw may ask for, as the device's caps say. Below it
   no count, offset or size of a draw overflows. */
inline constexpr uint32_t D3D8_PRIMITIVES_MAX = 0x000FFFFFu;

/* The vertices a draw reads: `count` of them from number `first`, of which an
   indexed draw may skip some. */
struct D3D8VertexRange {
  uint32_t first, count;
};

/* 1 when the draw is no larger than that and every vertex the draw fetches lies
   inside its stream of `stride`-byte vertices, with those vertices in *range
   (no count when the primitive type is unknown); 0, counted and logged, when
   one does not or the indices cannot be read. */
int d3d8_draw_range_ok(const D3D8DrawRequest *req, uint32_t stride,
                       D3D8VertexRange *range);

struct D3D8IndexSpan {
  uint32_t low, high;
};

/* The lowest and highest of `count` indices from `first` in `indices` (32-bit
   when `is32`, else 16-bit). `serial` names the buffer's uploaded contents
   (gpu_buffer_serial): a range already scanned under the same serial is
   answered without reading the indices again. 0 is no serial, and always
   scans. */
D3D8IndexSpan d3d8_index_span(uint64_t serial, const void *indices, int is32,
                              uint32_t first, uint32_t count);

void d3d8_draw_range_report(void);

} // namespace x2::d3d8
