/*
 * box_cull.cpp against hand-worked cases. The spill cases are the ones that
 * pin the guest's precision: each builds a sum whose low bits exist only if
 * the named value stayed in an x87 register, so a spill map that rounds one
 * value too many -- or too few -- comes out as 0 where the guest has a power
 * of two, or the reverse.
 */
#include "box_cull.h"
#include "x87_exact.h"

#include "x87.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect_float(const char *what, float got, float want) {
  if (got != want || signbit(got) != signbit(want)) {
    fprintf(stderr, "FAIL %s: got %.9g, want %.9g\n", what, (double)got,
            (double)want);
    failures++;
  }
}

static void expect_status(const char *what, uint16_t got, uint16_t want) {
  if (got != want) {
    fprintf(stderr, "FAIL %s: got %04x, want %04x\n", what, got, want);
    failures++;
  }
}

static void expect_verdict(const char *what, x2::native::BoxCullVerdict got,
                           x2::native::BoxCullVerdict want) {
  if (got != want) {
    fprintf(stderr, "FAIL %s: got %d, want %d\n", what, (int)got, (int)want);
    failures++;
  }
}

/* max - min per axis; a subtraction whose operands are swapped comes out
   negated. */
static void test_extent(void) {
  const float box[6] = {1.0f, -2.0f, 3.0f, 5.0f, 6.0f, 3.0f};
  float extent[3];
  x2::native::box_cull_extent(extent, box);
  expect_float("extent x", extent[0], 4.0f);
  expect_float("extent y", extent[1], 8.0f);
  expect_float("extent z", extent[2], 0.0f);
}

static void test_identity_corners(void) {
  const float min[3] = {1.0f, 2.0f, 3.0f};
  const float extent[3] = {4.0f, 8.0f, 16.0f};
  const float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float out[x2::native::BOX_CULL_CORNER_FLOATS];
  x2::native::box_cull_corners(out, min, extent, matrix, 0.0f);
  for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
    char what[64];
    snprintf(what, sizeof what, "identity corner %u", c);
    expect_float(what, out[c * 4u + 0u], (c & 4u) ? 5.0f : 1.0f);
    expect_float(what, out[c * 4u + 1u], (c & 2u) ? 10.0f : 2.0f);
    expect_float(what, out[c * 4u + 2u], (c & 1u) ? 19.0f : 3.0f);
    expect_float(what, out[c * 4u + 3u], 1.0f);
  }
}

/* x keeps its base in a register, y spills it: corner 4 is base - 1 with
   base = 1 + 2^-30, which survives only unrounded. */
static void test_base_spill(void) {
  const float tiny = ldexpf(1.0f, -30);
  const float min[3] = {tiny, 0.0f, 0.0f};
  const float extent[3] = {-1.0f, 0.0f, 0.0f};
  float matrix[16] = {0};
  matrix[0] = matrix[1] = 1.0f;   /* x and y read min.x and extent.x */
  matrix[12] = matrix[13] = 1.0f; /* and are translated by 1 */
  float out[x2::native::BOX_CULL_CORNER_FLOATS];
  x2::native::box_cull_corners(out, min, extent, matrix, 0.0f);
  expect_float("x base stays extended", out[4u * 4u + 0u], tiny);
  expect_float("y base is spilled", out[4u * 4u + 1u], 0.0f);
}

/* y keeps extent.x's term in a register, z spills it: (1 + 2^-23)^2 carries
   a 2^-46 that only the unrounded product has. */
static void test_term_spill(void) {
  const float near_one = 1.0f + ldexpf(1.0f, -23);
  const float min[3] = {0.0f, 0.0f, 0.0f};
  const float extent[3] = {near_one, 0.0f, 0.0f};
  float matrix[16] = {0};
  matrix[1] = matrix[2] = near_one;
  matrix[13] = matrix[14] = -(1.0f + ldexpf(1.0f, -22));
  float out[x2::native::BOX_CULL_CORNER_FLOATS];
  x2::native::box_cull_corners(out, min, extent, matrix, 0.0f);
  expect_float("y term0 stays extended", out[4u * 4u + 1u], ldexpf(1.0f, -46));
  expect_float("z term0 is spilled", out[4u * 4u + 2u], 0.0f);
}

static void fill_corners(float corners[x2::native::BOX_CULL_CORNER_FLOATS],
                         float x, float w) {
  for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
    corners[c * 4u + 0u] = x;
    corners[c * 4u + 1u] = 0.0f;
    corners[c * 4u + 2u] = 0.0f;
    corners[c * 4u + 3u] = w;
  }
}

static uint32_t g_rng = 0x9E3779B9u;

static uint32_t rng(void) {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 17;
  g_rng ^= g_rng << 5;
  return g_rng;
}

static float float_bits(uint32_t bits) {
  float f;
  memcpy(&f, &bits, sizeof f);
  return f;
}

/* A value from the classes where a comparison and the guest's arithmetic
   could part: signed zeros, subnormals, the ends of the range, one ulp either
   side of `near`, `near` itself and its negation, and any bit pattern. */
static float edge_value(float near) {
  switch (rng() % 9u) {
  case 0:
    return (rng() & 1u) ? -0.0f : 0.0f;
  case 1:
    return float_bits((rng() & 0x807fffffu) | 1u);
  case 2:
    return (rng() & 1u) ? -FLT_MAX : FLT_MAX;
  case 3:
    return nextafterf(near, INFINITY);
  case 4:
    return nextafterf(near, -INFINITY);
  case 5:
    return near;
  case 6:
    return -near;
  case 7:
    return (float)((int)(rng() % 7u) - 3);
  default:
    return float_bits(rng());
  }
}

/* The comparison path against the guest's arithmetic, corner by corner. */
static void test_corner_code_matches_extended(void) {
  enum { CORNERS = 2000000 };
  unsigned compared = 0, finite = 0;
  for (unsigned n = 0; n < CORNERS; n++) {
    float corner[4];
    corner[3] = edge_value(1.0f);
    for (unsigned axis = 0; axis < 3u; axis++)
      corner[axis] = edge_value(corner[3]);
    const unsigned fast = x2::native::box_cull_corner_code(corner);
    const unsigned exact = x2::native::box_cull_corner_code_extended(corner);
    compared++;
    finite += isfinite(corner[0]) && isfinite(corner[1]) &&
              isfinite(corner[2]) && isfinite(corner[3]);
    if (fast != exact) {
      fprintf(stderr,
              "FAIL corner code: [%a %a %a %a] compares to 0x%02x, the "
              "guest's arithmetic gives 0x%02x\n",
              (double)corner[0], (double)corner[1], (double)corner[2],
              (double)corner[3], fast, exact);
      failures++;
      return;
    }
  }
  if (finite < compared / 2u) {
    fprintf(stderr, "FAIL corner code: only %u of %u corners were finite\n",
            finite, compared);
    failures++;
  }
}

/* box_cull_corners against the guest's own steps, bit for bit, over boxes
   and matrices drawn from the same classes -- a zero base, non-finite terms
   and a `zero` that is -0 or not zero at all included. */
static void test_corners_match_guest_order(void) {
  enum { BOXES = 200000 };
  const float zeros[4] = {0.0f, 0.0f, -0.0f, 0.5f};
  for (unsigned n = 0; n < BOXES; n++) {
    float min[3], extent[3], matrix[16];
    float fast[x2::native::BOX_CULL_CORNER_FLOATS],
        guest[x2::native::BOX_CULL_CORNER_FLOATS];
    const float zero = zeros[rng() % 4u];
    for (unsigned i = 0; i < 3u; i++) {
      min[i] = (rng() % 4u) ? edge_value(1.0f) : 0.0f;
      extent[i] = edge_value(min[i]);
    }
    for (unsigned i = 0; i < 16u; i++)
      matrix[i] = (rng() % 4u) ? edge_value(1.0f) : 0.0f;
    x2::native::box_cull_corners(fast, min, extent, matrix, zero);
    x2::native::box_cull_corners_guest_order(guest, min, extent, matrix, zero);
    if (memcmp(fast, guest, sizeof fast) != 0) {
      for (unsigned f = 0; f < x2::native::BOX_CULL_CORNER_FLOATS; f++) {
        if (memcmp(&fast[f], &guest[f], sizeof fast[f]) != 0) {
          fprintf(stderr,
                  "FAIL corners: box %u corner %u axis %u is %a, the guest's "
                  "steps give %a (zero %a)\n",
                  n, f / 4u, f % 4u, (double)fast[f], (double)guest[f],
                  (double)zero);
          break;
        }
      }
      failures++;
      return;
    }
  }
}

/* The guest's verdict from its own per-corner arithmetic: behind when every
   w has its sign bit, outside when some plane has no corner inside it,
   inside when every corner is inside every plane. */
static x2::native::BoxCullVerdict
guest_verdict(const float corners[x2::native::BOX_CULL_CORNER_FLOATS]) {
  unsigned behind = 1u, inside_all = 0x3fu, inside_any = 0u;
  for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
    behind &= signbit(corners[c * 4u + 3u]) ? 1u : 0u;
    const unsigned code =
        x2::native::box_cull_corner_code_extended(&corners[c * 4u]);
    inside_all &= code;
    inside_any |= code;
  }
  if (behind || inside_any != 0x3fu)
    return x2::native::kBoxCullOutside;
  return inside_all == 0x3fu ? x2::native::kBoxCullInside
                             : x2::native::kBoxCullUndecided;
}

/* Whole boxes through box_cull_classify, which decides an all-finite box
   without looking at a corner at a time: corners scattered about one w so
   every verdict comes up, and now and then a non-finite value. */
static void test_classify_matches_guest(void) {
  enum { BOXES = 300000 };
  unsigned seen[3] = {0, 0, 0};
  for (unsigned n = 0; n < BOXES; n++) {
    float corners[x2::native::BOX_CULL_CORNER_FLOATS];
    const float w = edge_value(1.0f);
    for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
      corners[c * 4u + 3u] = (rng() % 8u) ? w : edge_value(w);
      for (unsigned axis = 0; axis < 3u; axis++) {
        corners[c * 4u + axis] = (rng() % 64u)
                                     ? w * ((float)(rng() % 9u) - 4.0f) / 3.0f
                                     : edge_value(w);
      }
    }
    const x2::native::BoxCullVerdict got =
        x2::native::box_cull_classify(corners);
    const x2::native::BoxCullVerdict want = guest_verdict(corners);
    seen[want]++;
    if (got != want) {
      fprintf(stderr,
              "FAIL classify: box %u is %d, the guest's arithmetic "
              "gives %d\n",
              n, (int)got, (int)want);
      failures++;
      return;
    }
  }
  if (!seen[x2::native::kBoxCullUndecided] ||
      !seen[x2::native::kBoxCullInside] || !seen[x2::native::kBoxCullOutside]) {
    fprintf(stderr,
            "FAIL classify: verdicts seen %u undecided, %u inside, "
            "%u outside -- one never came up\n",
            seen[0], seen[1], seen[2]);
    failures++;
  }
}

static float uniform(float lo, float hi) {
  return lo + (hi - lo) * (float)(rng() >> 8) * 0x1p-24f;
}

/* The bounded verdict against classify and the guard band over the exact
   corners, on ordinary boxes and on boxes whose translation puts one corner
   within a few ulps of a plane, the frustum's or the guard band's -- where
   only a sound bound keeps the sign honest. */
static void test_bounded_verdict_matches_exact(void) {
  enum { BOXES = 1000000 };
  static const float kScales[4] = {0.75f, 0.1f, 1.0f, 1.5f};
  unsigned ordinary = 0, ordinary_decided = 0;
  unsigned near_plane = 0, near_decided = 0;
  unsigned seen[6] = {0};
  for (unsigned n = 0; n < BOXES; n++) {
    float bounds[6], extent[3], matrix[16];
    const float *const min = bounds;
    for (unsigned i = 0; i < 3u; i++) {
      bounds[i] = uniform(-4.0f, 4.0f);
      bounds[3u + i] = bounds[i] + uniform(0.0f, 4.0f);
    }
    x2::native::box_cull_extent(extent, bounds);
    for (unsigned i = 0; i < 16u; i++)
      matrix[i] = uniform(-2.0f, 2.0f);
    matrix[15] = uniform(2.0f, 12.0f);
    const x2::native::BoxCullGuardBand guard = {kScales[rng() % 4u], 1.0f};
    const int crafted = (rng() & 1u) != 0u;
    if (crafted) {
      /* Move axis `a`'s translation so corner `c` sits on the plane v = s*w,
         then nudge it a few ulps. */
      const unsigned c = rng() % 8u, a = rng() % 3u;
      const double band = (rng() & 1u) ? 1.0 : 1.0 / guard.scale;
      const double s = (rng() & 1u) ? band : -band;
      double v = 0.0, w = matrix[15];
      for (unsigned k = 0; k < 3u; k++) {
        const double at = min[k] + (((c >> (2u - k)) & 1u) ? extent[k] : 0.0f);
        v += at * matrix[k * 4u + a];
        w += at * matrix[k * 4u + 3u];
      }
      float t = (float)(s * w - v);
      for (unsigned step = rng() % 5u; step; step--)
        t = nextafterf(t, (rng() & 1u) ? INFINITY : -INFINITY);
      matrix[12u + a] = t;
    }
    x2::native::BoxCullFrustum frustum;
    x2::native::box_cull_prepare(&frustum, matrix, guard, 0.0f);
    const x2::native::BoxCullVerdict bounded =
        x2::native::box_cull_bounded_verdict(&frustum, bounds);
    const int certain = bounded != x2::native::kBoxCullUndecided;
    ordinary += !crafted;
    ordinary_decided += !crafted && certain;
    near_plane += (unsigned)crafted;
    near_decided += crafted && certain;
    seen[bounded]++;
    if (!certain)
      continue;
    float corners[x2::native::BOX_CULL_CORNER_FLOATS];
    x2::native::box_cull_corners(corners, min, extent, matrix, 0.0f);
    x2::native::BoxCullVerdict exact = x2::native::box_cull_classify(corners);
    if (exact == x2::native::kBoxCullUndecided)
      exact = x2::native::box_cull_guard_band(corners, guard);
    if (bounded != exact) {
      fprintf(stderr,
              "FAIL bounded verdict: box %u is %d, the exact corners give "
              "%d\n",
              n, (int)bounded, (int)exact);
      failures++;
      return;
    }
  }
  if (ordinary_decided < ordinary - ordinary / 100u ||
      near_decided == near_plane || !seen[1] || !seen[2] || !seen[3] ||
      !seen[5]) {
    fprintf(stderr,
            "FAIL bounded verdict: %u of %u ordinary and %u of %u "
            "near-plane boxes decided; %u inside, %u outside, %u crossing the "
            "band, %u inside it\n",
            ordinary_decided, ordinary, near_decided, near_plane, seen[1],
            seen[2], seen[3], seen[5]);
    failures++;
  }
  printf("box_cull bounded: %u of %u ordinary and %u of %u near-plane boxes "
         "decided\n",
         ordinary_decided, ordinary, near_decided, near_plane);
}

/* What the bounded verdict must leave to the exact path, and what a prepared
   frustum answers for. */
static void test_bounded_verdict_declines(void) {
  const float unit[6] = {-0.5f, -0.5f, -0.5f, 0.5f, 0.5f, 0.5f};
  const float huge[6] = {-0x1p110f, 0, 0, 0x1p110f, 1, 1};
  const float nan_box[6] = {NAN, 0, 0, 1, 1, 1};
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const x2::native::BoxCullGuardBand guard = {0.5f, 1.0f};
  x2::native::BoxCullFrustum frustum;
  x2::native::box_cull_prepare(&frustum, identity, guard, 0.0f);
  expect_verdict("bounded, a box inside",
                 x2::native::box_cull_bounded_verdict(&frustum, unit),
                 x2::native::kBoxCullInside);
  expect_verdict("bounded, a box too large for the bound",
                 x2::native::box_cull_bounded_verdict(&frustum, huge),
                 x2::native::kBoxCullUndecided);
  expect_verdict("bounded, a NaN box",
                 x2::native::box_cull_bounded_verdict(&frustum, nan_box),
                 x2::native::kBoxCullUndecided);
  float moved[16];
  memcpy(moved, identity, sizeof moved);
  moved[12] = 0x1p-20f;
  const x2::native::BoxCullGuardBand other = {0.75f, 1.0f};
  if (!x2::native::box_cull_prepared_for(frustum, identity, guard, 0.0f) ||
      x2::native::box_cull_prepared_for(frustum, moved, guard, 0.0f) ||
      x2::native::box_cull_prepared_for(frustum, identity, other, 0.0f) ||
      x2::native::box_cull_prepared_for(frustum, identity, guard, 0.5f)) {
    fprintf(stderr, "FAIL a prepared frustum answers for the wrong values\n");
    failures++;
  }
  x2::native::box_cull_prepare(&frustum, identity, guard, 0.5f);
  expect_verdict("bounded, a guest zero that is not zero",
                 x2::native::box_cull_bounded_verdict(&frustum, unit),
                 x2::native::kBoxCullUndecided);
}

/* The guard-band test in the guest's own steps: scaled x and y kept in
   extended registers, scaled z spilled to a float, each -w -/+ v rounded to
   a float and its sign bit taken. */
static x2::native::BoxCullVerdict
guest_guard_band(const float corners[x2::native::BOX_CULL_CORNER_FLOATS],
                 float scale) {
  unsigned inside_all = 0x3fu;
  for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
    const float *corner = &corners[c * 4u];
    const long double neg_w = -(long double)corner[3];
    const long double v[3] = {(long double)scale * corner[0],
                              (long double)scale * corner[1],
                              (float)((long double)scale * corner[2])};
    unsigned code = 0u;
    for (unsigned axis = 0; axis < 3u; axis++) {
      code |= (signbit((float)(neg_w - v[axis])) ? 1u : 0u) << (2u * axis);
      code |= (signbit((float)(neg_w + v[axis])) ? 1u : 0u) << (2u * axis + 1u);
    }
    inside_all &= code;
  }
  return inside_all == 0x3fu ? x2::native::kBoxCullInsideGuardBand
                             : x2::native::kBoxCullCrossesGuardBand;
}

/* Crossing boxes against scales about one: the guest's steps and
   box_cull_guard_band agree, and both answers come up. */
static void test_guard_band_matches_guest(void) {
  enum { BOXES = 200000 };
  unsigned inside = 0, crosses = 0;
  for (unsigned n = 0; n < BOXES; n++) {
    float corners[x2::native::BOX_CULL_CORNER_FLOATS];
    const float w = edge_value(1.0f);
    for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
      corners[c * 4u + 3u] = (rng() % 8u) ? w : edge_value(w);
      for (unsigned axis = 0; axis < 3u; axis++) {
        corners[c * 4u + axis] = (rng() % 16u)
                                     ? w * ((float)(rng() % 9u) - 4.0f) / 3.0f
                                     : edge_value(w);
      }
    }
    const float scale = (rng() % 4u) ? 0.75f : edge_value(0.5f);
    const x2::native::BoxCullGuardBand guard = {scale, 1.0f};
    const x2::native::BoxCullVerdict got =
        x2::native::box_cull_guard_band(corners, guard);
    if (got == x2::native::kBoxCullUndecided) {
      continue; /* a non-finite value: the guest body decides it */
    }
    const x2::native::BoxCullVerdict want =
        scale == 1.0f ? x2::native::kBoxCullCrossesGuardBand
                      : guest_guard_band(corners, scale);
    inside += want == x2::native::kBoxCullInsideGuardBand;
    crosses += want == x2::native::kBoxCullCrossesGuardBand;
    if (got != want) {
      fprintf(stderr,
              "FAIL guard band: box %u at scale %a is %d, the guest's steps "
              "give %d\n",
              n, (double)scale, (int)got, (int)want);
      failures++;
      return;
    }
  }
  if (!inside || !crosses) {
    fprintf(stderr,
            "FAIL guard band: %u inside and %u crossing -- one never "
            "came up\n",
            inside, crosses);
    failures++;
  }
}

static void test_guard_band(void) {
  /* FCOMP scale, one: C3 equal, C0 below, neither above; C1 cleared, the
     rest of the word kept. */
  const uint16_t before = 0x0224;
  const x2::native::BoxCullGuardBand equal = {1.0f, 1.0f}, below = {0.5f, 1.0f},
                                     above = {2.0f, 1.0f};
  expect_status("status after scale == one",
                x2::native::box_cull_guard_band_status(before, equal), 0x4024);
  expect_status("status after scale < one",
                x2::native::box_cull_guard_band_status(before, below), 0x0124);
  expect_status("status after scale > one",
                x2::native::box_cull_guard_band_status(before, above), 0x0024);

  float corners[x2::native::BOX_CULL_CORNER_FLOATS];
  const x2::native::BoxCullGuardBand unit = {1.0f, 1.0f};
  const x2::native::BoxCullGuardBand half = {0.5f, 1.0f};
  fill_corners(corners, 1.5f, 1.0f);
  expect_verdict("a scale of one never tests the band",
                 x2::native::box_cull_guard_band(corners, unit),
                 x2::native::kBoxCullCrossesGuardBand);
  expect_verdict("inside the band at half scale",
                 x2::native::box_cull_guard_band(corners, half),
                 x2::native::kBoxCullInsideGuardBand);
  /* The guest compares the scale with one before it looks at a corner. */
  fill_corners(corners, 0.0f, 1.0f);
  expect_verdict("a scale of one answers 3 even for a box inside",
                 x2::native::box_cull_guard_band(corners, unit),
                 x2::native::kBoxCullCrossesGuardBand);
  fill_corners(corners, 3.0f, 1.0f);
  expect_verdict("outside the band at half scale",
                 x2::native::box_cull_guard_band(corners, half),
                 x2::native::kBoxCullCrossesGuardBand);
  /* x is scaled in a register: (1 - 2^-23)(1 + 2^-23) = 1 - 2^-46 < w. */
  const x2::native::BoxCullGuardBand close = {1.0f - 0x1p-23f, 1.0f};
  fill_corners(corners, 1.0f + 0x1p-23f, 1.0f);
  expect_verdict("a scaled x is not rounded",
                 x2::native::box_cull_guard_band(corners, close),
                 x2::native::kBoxCullInsideGuardBand);
  /* z is spilled: the same product rounds to 1.0f, which is not < w. */
  fill_corners(corners, 0.0f, 1.0f);
  for (unsigned c = 0; c < x2::native::BOX_CULL_CORNERS; c++) {
    corners[c * 4u + 2u] = 1.0f + 0x1p-23f;
  }
  expect_verdict("a scaled z is spilled to a float",
                 x2::native::box_cull_guard_band(corners, close),
                 x2::native::kBoxCullCrossesGuardBand);
  const x2::native::BoxCullGuardBand nan_scale = {NAN, 1.0f};
  expect_verdict("a NaN scale is the guest body's",
                 x2::native::box_cull_guard_band(corners, nan_scale),
                 x2::native::kBoxCullUndecided);
  corners[5] = INFINITY;
  expect_verdict("an infinite corner is the guest body's",
                 x2::native::box_cull_guard_band(corners, half),
                 x2::native::kBoxCullUndecided);
}

static void test_classify(void) {
  float corners[x2::native::BOX_CULL_CORNER_FLOATS];
  fill_corners(corners, 0.0f, 1.0f);
  expect_verdict("centred box", x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullInside);

  fill_corners(corners, 0.0f, -1.0f);
  expect_verdict("behind the eye", x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullOutside);

  /* -0.0 has its sign bit: the guest's first test reads w as an integer. */
  fill_corners(corners, 0.0f, -0.0f);
  expect_verdict("w of -0 counts as behind",
                 x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullOutside);

  fill_corners(corners, 2.0f, 1.0f);
  expect_verdict("right of the frustum", x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullOutside);

  fill_corners(corners, 0.0f, 1.0f);
  corners[0] = 2.0f;
  expect_verdict("straddling a plane", x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullUndecided);

  /* -w - x is +0 exactly on the left plane, and +0 has no sign bit. */
  fill_corners(corners, -1.0f, 1.0f);
  expect_verdict("on the left plane", x2::native::box_cull_classify(corners),
                 x2::native::kBoxCullOutside);
}

/* A box right of the view whose shadow falls to the left into it is kept; one
   whose shadow falls short, or the other way, is not. */
static void test_shadow_into_the_view(void) {
  const float box[6] = {2.0f, -0.5f, -0.5f, 3.0f, 0.5f, 0.5f};
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const x2::native::BoxCullGuardBand guard = {0.5f, 1.0f};
  const float into[4] = {-1.5f, 0, 0, 0}, shy[4] = {-0.5f, 0, 0, 0},
              away[4] = {1.5f, 0, 0, 0};
  x2::native::BoxCullFrustum frustum;
  x2::native::box_cull_prepare(&frustum, identity, guard, 0.0f);
  if (x2::native::box_cull_sweep_outside(&frustum, box, into) ||
      !x2::native::box_cull_sweep_outside(&frustum, box, shy) ||
      !x2::native::box_cull_sweep_outside(&frustum, box, away)) {
    fprintf(stderr, "FAIL a shadow falling into the view is misjudged\n");
    failures++;
  }
}

int main(void) {
#if X86P_EXACT_LONG_DOUBLE && (defined(__x86_64__) || defined(__i386__))
  if (!x87_exact_host()) {
    fprintf(stderr, "FAIL: an x87 host whose control word is not the "
                    "process default\n");
    return 1;
  }
  test_extent();
  test_identity_corners();
  test_base_spill();
  test_term_spill();
  test_classify();
  test_corner_code_matches_extended();
  test_corners_match_guest_order();
  test_classify_matches_guest();
  test_guard_band();
  test_guard_band_matches_guest();
  test_bounded_verdict_matches_exact();
  test_bounded_verdict_declines();
  test_shadow_into_the_view();
#else
  /* No x87 here: the overrides must decline, and that is the whole test. */
  if (x87_exact_host()) {
    fprintf(stderr, "FAIL: box_cull claims exactness without an x87 unit\n");
    return 1;
  }
  printf("box_cull: no x87 unit; the overrides run the guest body\n");
#endif
  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("box_cull: ok\n");
  return 0;
}
