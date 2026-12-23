/*
 * gpu_vertex_bounds: the box of the vertices a draw reads, remembered by the
 * upload serial of the buffer holding them. A repeat under the same serial is
 * answered without reading; a new serial, another range or layout, or serial 0
 * reads. A draw that cannot be boxed says so.
 */
#include "gpu_vertex_bounds.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

static int failures;

static void expect(const char *what, int ok) {
  if (!ok) {
    fprintf(stderr, "FAIL %s\n", what);
    failures++;
  }
}

typedef struct {
  float weight;
  float position[3];
} Vertex;

static int holds(const x2::gpu::GpuVertexBox *box, float x0, float y0, float z0,
                 float x1, float y1, float z1) {
  const float want[6] = {x0, y0, z0, x1, y1, z1};
  return memcmp(box, want, sizeof want) == 0;
}

int main(void) {
  Vertex vertices[5] = {{99.0f, {900.0f, 900.0f, 900.0f}},
                        {99.0f, {1.0f, -2.0f, 3.0f}},
                        {99.0f, {-4.0f, 5.0f, 6.0f}},
                        {99.0f, {0.5f, 0.0f, -7.0f}},
                        {99.0f, {-900.0f, -900.0f, -900.0f}}};
  x2::gpu::GpuVertexBox box;
  GpuDraw draw;
  memset(&draw, 0, sizeof draw);
  draw.vertex_stride = sizeof(Vertex);
  draw.pos_offset = offsetof(Vertex, position);
  draw.range_first = 1;
  draw.range_count = 3;
  expect("a draw that names no vertices has no box",
         !x2::gpu::gpu_vertex_bounds(&draw, 1, &box));

  draw.vertex_source = vertices;
  expect("the range's own vertices, not its neighbours",
         x2::gpu::gpu_vertex_bounds(&draw, 1, &box) &&
             holds(&box, -4.0f, -2.0f, -7.0f, 1.0f, 5.0f, 6.0f));
  vertices[1].position[0] = 50.0f;
  expect("the same upload is answered without reading",
         x2::gpu::gpu_vertex_bounds(&draw, 1, &box) && box.high[0] == 1.0f);
  expect("a new upload is read",
         x2::gpu::gpu_vertex_bounds(&draw, 2, &box) && box.high[0] == 50.0f);
  draw.range_count = 2;
  expect("another range of that upload is read",
         x2::gpu::gpu_vertex_bounds(&draw, 2, &box) && box.low[2] == 3.0f);
  draw.pos_offset = 0;
  expect("another layout of that range is read",
         x2::gpu::gpu_vertex_bounds(&draw, 2, &box) && box.low[0] == 99.0f);
  draw.pos_offset = offsetof(Vertex, position);
  vertices[1].position[0] = 60.0f;
  expect("serial 0 always reads",
         x2::gpu::gpu_vertex_bounds(&draw, 0, &box) && box.high[0] == 60.0f);

  /* Uploads that share a slot must not take each other's box: 20000 serials
     over 4096 slots. */
  for (uint64_t serial = 3; serial < 20000u; serial++) {
    vertices[1].position[0] = (float)serial + 100.0f;
    if (!x2::gpu::gpu_vertex_bounds(&draw, serial, &box) ||
        box.high[0] != (float)serial + 100.0f) {
      expect("an upload sharing a slot is read", 0);
      break;
    }
  }

  vertices[2].position[1] = NAN;
  expect("a position that is not a number has no box",
         !x2::gpu::gpu_vertex_bounds(&draw, 30000, &box));
  expect("nor has it when asked again",
         !x2::gpu::gpu_vertex_bounds(&draw, 30000, &box));
  vertices[2].position[1] = INFINITY;
  expect("nor has an endless one",
         !x2::gpu::gpu_vertex_bounds(&draw, 30001, &box));
  vertices[2].position[1] = 0.0f;
  draw.programmable = 1;
  expect("a vertex program's draw has no box",
         !x2::gpu::gpu_vertex_bounds(&draw, 30002, &box));

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("gpu_vertex_bounds: ok\n");
  return 0;
}
