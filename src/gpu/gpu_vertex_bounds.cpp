/* gpu_vertex_bounds.cpp -- see gpu_vertex_bounds.h. */
#include "gpu_vertex_bounds.h"

#include "../native/x2_log.h"

#include <cmath>
#include <cstring>

namespace x2::gpu {
namespace {

struct Entry {
  uint64_t serial;
  uint32_t first, count, stride;
  int pos_offset;
  int finite;
  GpuVertexBox box;
};

/* Direct-mapped: a colliding range replaces the entry, which costs one more
   reading and never a wrong box, since the whole key is compared. */
constexpr uint32_t kEntries = 4096;
Entry g_entries[kEntries];
unsigned long g_kept, g_measured;
unsigned long long g_vertices_read;

int measure(const GpuDraw *draw, GpuVertexBox *box) {
  const uint8_t *at = static_cast<const uint8_t *>(draw->vertex_source) +
                      (size_t)draw->range_first * draw->vertex_stride +
                      draw->pos_offset;
  float low[3], high[3], sum = 0.0f;
  memcpy(low, at, sizeof low);
  memcpy(high, at, sizeof high);
  for (uint32_t i = 0; i < draw->range_count; i++, at += draw->vertex_stride) {
    float p[3];
    memcpy(p, at, sizeof p);
    for (int k = 0; k < 3; k++) {
      low[k] = p[k] < low[k] ? p[k] : low[k];
      high[k] = p[k] > high[k] ? p[k] : high[k];
      sum += p[k] * 0.0f; /* stays 0 until a position is not finite */
    }
  }
  g_measured++;
  g_vertices_read += draw->range_count;
  memcpy(box->low, low, sizeof low);
  memcpy(box->high, high, sizeof high);
  return std::isfinite(sum);
}

} // namespace

int gpu_vertex_bounds(const GpuDraw *draw, uint64_t serial, GpuVertexBox *out) {
  if (!draw->vertex_source || !draw->range_count || draw->programmable ||
      draw->pos_offset < 0)
    return 0;
  if (!serial)
    return measure(draw, out);
  const uint64_t key = serial * 0x9E3779B97F4A7C15ull ^
                       ((uint64_t)draw->range_first << 32) ^ draw->range_count;
  Entry *e = &g_entries[(key >> 20) % kEntries];
  if (e->serial != serial || e->first != draw->range_first ||
      e->count != draw->range_count || e->stride != draw->vertex_stride ||
      e->pos_offset != draw->pos_offset) {
    e->serial = serial;
    e->first = draw->range_first;
    e->count = draw->range_count;
    e->stride = draw->vertex_stride;
    e->pos_offset = draw->pos_offset;
    e->finite = measure(draw, &e->box);
  } else {
    g_kept++;
  }
  *out = e->box;
  return e->finite;
}

void gpu_vertex_bounds_report(void) {
  x2_log_info("  gpu vertex bounds: %lu range(s) measured over %llu vertices, "
              "%lu answered from an earlier reading of the same upload\n",
              g_measured, g_vertices_read, g_kept);
}

} // namespace x2::gpu
