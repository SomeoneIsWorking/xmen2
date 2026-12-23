/*
 * trail_ribbon.hpp -- the ribbon a trail draws through its last positions, as
 * XMen2.exe builds it (0x0040c0e0; decomp docs/notes/trails.md), in the guest's
 * x87 order and 32-bit spills (x87_exact.h).
 *
 * Pure: the trail's numbers in, vertices out.
 */
#pragma once

#include "x87_exact.h"

#include <cstdint>

namespace x2::native {

inline constexpr int kTrailPoints = 24;

/* a t^2 + b t + c */
struct TrailCurve {
  float a, b, c;
};

/* One held to a range. */
struct TrailHeldCurve {
  TrailCurve curve;
  float most, least;
};

struct Trail {
  const TrailCurve *colour[4]; /* the packed colour's bytes, low to high */
  TrailHeldCurve half_width;
  TrailHeldCurve repeats;
  float repeat_length;
  int count;  /* points in use, 3..kTrailPoints */
  int oldest; /* the first of them, 0..kTrailPoints - 1 */
  const float *points;
  const float *lengths;
  bool never_fades;
  bool colour_times_alpha;
};

struct TrailVertex {
  float position[3];
  float uv[2];
  uint32_t colour;
};

/* Two at either end, eight a segment between, two for the last one. */
inline constexpr int kTrailVertices = 4 + 8 * (kTrailPoints - 3) + 2;

/* The ribbon at `progress`, its sides turned about `axis`; the number of
   vertices written to `out`. The guest's first use of the progress is before it
   is stored as a float, hence the wide one. */
int trail_ribbon(const Trail &trail, x87_real progress, const float (&axis)[3],
                 TrailVertex (&out)[kTrailVertices]);

} // namespace x2::native
