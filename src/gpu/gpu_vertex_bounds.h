/*
 * The box around the vertices a draw reads, in the space the vertex buffer
 * holds them in.
 */
#pragma once

#include "gpu_draw.h"

#include <cstdint>

namespace x2::gpu {

struct GpuVertexBox {
  float low[3], high[3];
};

/* 1 with the box of `draw`'s positions in *out; 0 when the draw does not say
   which vertices it reads, its positions come from a vertex program, or one of
   them is not finite. `serial` names the vertex buffer's uploaded contents
   (gpu_buffer_serial): a range measured under a serial is not read again while
   its entry lasts. 0 is no serial, and always reads. */
int gpu_vertex_bounds(const GpuDraw *draw, uint64_t serial, GpuVertexBox *out);

void gpu_vertex_bounds_report(void);

} // namespace x2::gpu
