/* d3d8_draw_range.cpp -- see d3d8_draw_range.h. */
#include "d3d8_draw_range.h"

#include "../native/x2_log.h"
#include "guest_memory.h"

#include <stdint.h>

uint32_t d3d8_element_count(uint32_t prim_type, uint32_t prim_count) {
  switch (prim_type) {
  case D3DPT_POINTLIST:
    return prim_count;
  case D3DPT_LINELIST:
    return prim_count * 2u;
  case D3DPT_LINESTRIP:
    return prim_count + 1u;
  case D3DPT_TRIANGLELIST:
    return prim_count * 3u;
  case D3DPT_TRIANGLESTRIP:
  case D3DPT_TRIANGLEFAN:
    return prim_count + 2u;
  default:
    return 0;
  }
}

namespace x2::d3d8 {

/*
 * Does this draw read OUTSIDE the vertex buffer it is bound to?
 *
 * Nothing asked this question before, and a GPU page fault is what asking it
 * costs to miss: amdgpu killed a run with
 *
 *   [gfxhub] page fault ... Process x2native ... client 0x1b (UTCL2)
 *   ring gfx_0.0.0 timeout ... Ring gfx_0.0.0 reset succeeded
 *
 * A vertex fetch past the end of a buffer is the ordinary way to produce that,
 * and an index buffer whose contents outrun the stream bound beside it is the
 * ordinary way to produce THAT. D3D8 lets the guest set the two independently,
 * so the pairing is only wrong at the draw -- which is here.
 *
 * The check is exact, not a heuristic: the indices live in guest memory (they
 * are uploaded from there on Unlock), so the largest one this draw will
 * actually read is a fact available on the CPU. Reading them is O(indices),
 * and it is paid once per range of each upload: d3d8_index_span remembers the
 * answer by the index buffer's upload serial.
 *
 * Every outcome is counted, INCLUDING the one where the check could not run --
 * an indexed draw whose index buffer has no guest storage cannot be verified,
 * and "not verified" must never be filed under "fine".
 */
static unsigned long g_rng_checked, g_rng_unverifiable, g_rng_bad;
static uint64_t g_rng_worst_need;
static uint32_t g_rng_worst_have;

/*
 * The lowest and highest index of a range, by the upload serial of the buffer
 * holding it. Direct-mapped: a colliding range replaces the entry, which costs
 * one scan and never a wrong answer, since the whole key is compared.
 */
#define D3D8_INDEX_SPAN_ENTRIES 4096u

typedef struct IndexSpanEntry {
  uint64_t serial;
  uint32_t first, count;
  D3D8IndexSpan span;
} IndexSpanEntry;

static IndexSpanEntry g_index_span[D3D8_INDEX_SPAN_ENTRIES];
static unsigned long g_index_span_hits, g_index_span_scans;

template <typename Index>
static D3D8IndexSpan scan_span(const Index *p, uint32_t count) {
  D3D8IndexSpan span = {UINT32_MAX, 0};
  for (uint32_t i = 0; i < count; i++) {
    if (p[i] < span.low)
      span.low = p[i];
    if (p[i] > span.high)
      span.high = p[i];
  }
  return span;
}

static D3D8IndexSpan scan(const void *indices, int is32, uint32_t first,
                          uint32_t count) {
  g_index_span_scans++;
  return is32 ? scan_span((const uint32_t *)indices + first, count)
              : scan_span((const uint16_t *)indices + first, count);
}

D3D8IndexSpan d3d8_index_span(uint64_t serial, const void *indices, int is32,
                              uint32_t first, uint32_t count) {
  if (!serial)
    return scan(indices, is32, first, count);
  const uint64_t key = serial * 0x9E3779B97F4A7C15ull ^
                       ((uint64_t)first << 32) ^ (uint64_t)count;
  IndexSpanEntry *e = &g_index_span[(key >> 20) % D3D8_INDEX_SPAN_ENTRIES];
  if (e->serial == serial && e->first == first && e->count == count) {
    g_index_span_hits++;
    return e->span;
  }
  e->serial = serial;
  e->first = first;
  e->count = count;
  e->span = scan(indices, is32, first, count);
  return e->span;
}

int d3d8_draw_range_ok(const D3D8DrawRequest *req, uint32_t stride,
                       D3D8VertexRange *range) {
  *range = {0, 0};
  if (req->primitive_count > D3D8_PRIMITIVES_MAX) {
    x2_log_error("d3d8: a draw of %u primitives -- REFUSED, over the device's "
                 "%u.\n",
                 req->primitive_count, D3D8_PRIMITIVES_MAX);
    return 0;
  }
  const uint32_t n =
      d3d8_element_count(req->primitive_type, req->primitive_count);
  if (!n)
    return 1; /* nothing this can decide */
  uint64_t need = 0;

  if (req->index_buffer) {
    uint32_t esz = req->index_is_32bit ? 4u : 2u;
    uint64_t last = ((uint64_t)req->first_index + n) * esz;
    if (!req->index_guest_bytes || last > req->index_bytes) {
      /*
       * FAIL FAST: a draw whose index range cannot be checked is
       * REFUSED, not waved through.
       *
       * This used to return 1 -- "unverifiable, carry on" -- which is
       * how an unverified draw reaches the GPU and, if its indices do
       * run past the stream, page-faults the device and resets the card
       * for every process on it. Measured over a full gameplay run:
       * 0 of 273,289 draws land here, so refusing costs nothing today
       * and turns a future silent risk into a visible hole with a line
       * of log next to it.
       */
      g_rng_unverifiable++;
      if (g_rng_unverifiable <= 3)
        x2_log_error("d3d8: an indexed draw's range cannot be "
                     "checked (index guest 0x%08x, %u byte(s), first index "
                     "%u, %u indices needed) -- REFUSED rather than "
                     "submitted unverified.\n",
                     req->index_guest_bytes, req->index_bytes, req->first_index,
                     n);
      return 0;
    }
    const D3D8IndexSpan span =
        d3d8_index_span(gpu_buffer_serial(req->index_buffer),
                        guest_memory_const_pointer(req->index_guest_bytes),
                        req->index_is_32bit, req->first_index, n);
    need = (uint64_t)req->base_vertex + span.high + 1u;
    *range = {req->base_vertex + span.low, span.high - span.low + 1u};
  } else {
    need = (uint64_t)req->first_vertex + n;
    *range = {req->first_vertex, n};
  }
  if (!stride)
    return 1; /* every index reads the one vertex */
  const uint32_t have = req->vertex_bytes / stride;
  g_rng_checked++;
  if (need <= have)
    return 1;

  g_rng_bad++;
  if (!g_rng_worst_need || need - have > g_rng_worst_need - g_rng_worst_have) {
    g_rng_worst_need = need;
    g_rng_worst_have = have;
  }
  if (g_rng_bad <= 4)
    x2_log_error(
        "d3d8: a draw would fetch vertex %llu from a stream holding %u "
        "(%u bytes at stride %u) -- REFUSED. primitive type %u, %u "
        "primitive(s), base vertex %u, first index %u. Submitting it "
        "reads outside the buffer, which is how the GPU is made to page "
        "fault.\n",
        (unsigned long long)(need - 1u), have, req->vertex_bytes, stride,
        req->primitive_type, req->primitive_count, req->base_vertex,
        req->first_index);
  return 0;
}

void d3d8_draw_range_report(void) {
  /* ALWAYS, including the all-clear: "0 of 290002 draws read outside their
     stream" is a measurement, and a line that only appears when something is
     wrong cannot be told apart from a check that never ran. */
  x2_log_info(
      "        vertex range: %lu draw(s) checked, %lu read OUTSIDE their "
      "stream and were refused, %lu could not be checked (no host-"
      "readable indices, or indices past the end of their own buffer)\n",
      g_rng_checked, g_rng_bad, g_rng_unverifiable);
  if (g_rng_bad)
    x2_log_info("          worst: needed vertex %llu from a stream of %u\n",
                (unsigned long long)(g_rng_worst_need - 1u), g_rng_worst_have);
  x2_log_info("          index ranges: %lu answered from an earlier scan "
              "of the same upload, %lu scanned\n",
              g_index_span_hits, g_index_span_scans);
}

} // namespace x2::d3d8
