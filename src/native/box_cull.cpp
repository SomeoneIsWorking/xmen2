/* box_cull.cpp -- see box_cull.h. */
#include "box_cull.h"
#include "x87_exact.h"

#include "x87.h"

#include <math.h>
#include <string.h>

namespace x2::native {

/* The spill sets below are per-axis constants, and only inlining lets the
   compiler drop the rounding an axis does not take instead of computing both
   and selecting: these helpers are forced inline wherever the compiler can
   be told to. */
#if defined(__GNUC__) || defined(__clang__)
#define BOX_CULL_INLINE static inline __attribute__((always_inline))
#else
#define BOX_CULL_INLINE static inline
#endif

/* Which of an axis's values the guest spills through a 32-bit stack slot
   before it adds them, rather than keeping them in a register. */
enum {
  kSpillBase = 1u << 0,
  kSpillTerm0 = 1u << 1,
  kSpillTerm1 = 1u << 2,
  kSpillTerm2 = 1u << 3,
  kSpillAll = kSpillBase | kSpillTerm0 | kSpillTerm1 | kSpillTerm2,
};

/* Axis x stays in registers, y keeps only extent.x's term there, z and w are
   spilled whole. Each axis is its own call with its spill set a constant, so
   the compiler drops the rounding a value does not get instead of computing
   both and selecting with FCMOV -- which, over a table indexed in a loop, was
   the hottest part of the function. */
enum {
  kSpillsX = 0u,
  kSpillsY = kSpillBase | kSpillTerm1 | kSpillTerm2,
  kSpillsZW = kSpillAll,
};

BOX_CULL_INLINE x87_real spilled(x87_real value, unsigned spills,
                                 unsigned which) {
  return (spills & which) ? (x87_real)(float)value : value;
}

void box_cull_extent(float out[3], const float box[6]) {
  for (unsigned axis = 0; axis < 3u; axis++) {
    out[axis] = (float)((x87_real)box[3u + axis] - box[axis]);
  }
}

/* One axis's base, min through the matrix plus its translation, and the
   extents' terms, each spilled where the guest spills it. */
typedef struct AxisTerms {
  x87_real base, t0, t1, t2;
} AxisTerms;

BOX_CULL_INLINE AxisTerms axis_terms(const float min[3], const float extent[3],
                                     const float matrix[16], unsigned axis,
                                     unsigned spills) {
  AxisTerms t;
  t.base = spilled((((x87_real)min[0] * matrix[axis] +
                     (x87_real)min[2] * matrix[8u + axis]) +
                    (x87_real)min[1] * matrix[4u + axis]) +
                       matrix[12u + axis],
                   spills, kSpillBase);
  t.t0 = spilled((x87_real)extent[0] * matrix[axis], spills, kSpillTerm0);
  t.t1 = spilled((x87_real)extent[1] * matrix[4u + axis], spills, kSpillTerm1);
  t.t2 = spilled((x87_real)extent[2] * matrix[8u + axis], spills, kSpillTerm2);
  return t;
}

/* Corner c adds extent.z for bit 0 of c, extent.y for bit 1 and extent.x for
   bit 2; the guest multiplies the extents a corner leaves out by `zero` and
   adds that first. */
BOX_CULL_INLINE void guest_order_axis(float out[BOX_CULL_CORNER_FLOATS],
                                      unsigned axis, AxisTerms t, x87_real k) {
  out[0u * 4u + axis] = (float)t.base;
  out[1u * 4u + axis] = (float)(((t.t1 + t.t0) * k + t.base) + t.t2);
  out[2u * 4u + axis] = (float)(((t.t2 + t.t0) * k + t.base) + t.t1);
  out[3u * 4u + axis] = (float)(((t.t0 * k + t.base) + t.t2) + t.t1);
  out[4u * 4u + axis] = (float)(((t.t2 + t.t1) * k + t.base) + t.t0);
  out[5u * 4u + axis] = (float)(((t.t1 * k + t.base) + t.t2) + t.t0);
  out[6u * 4u + axis] = (float)(((t.t2 * k + t.base) + t.t1) + t.t0);
  out[7u * 4u + axis] = (float)(((t.base + t.t2) + t.t1) + t.t0);
}

/* A finite term times a zero `k` is a zero, and a zero plus a nonzero base
   is the base exactly, whatever either zero's sign: each corner is then the
   guest's own chain of adds without its first, and the chains share their
   prefixes. */
BOX_CULL_INLINE int zero_product_is_inert(AxisTerms t, x87_real k) {
  return k == 0.0L && t.base != 0.0L && isfinite(t.t0 + t.t1 + t.t2);
}

BOX_CULL_INLINE void inert_zero_axis(float out[BOX_CULL_CORNER_FLOATS],
                                     unsigned axis, AxisTerms t) {
  const x87_real b2 = t.base + t.t2, b1 = t.base + t.t1, b21 = b2 + t.t1;
  out[0u * 4u + axis] = (float)t.base;
  out[1u * 4u + axis] = (float)b2;
  out[2u * 4u + axis] = (float)b1;
  out[3u * 4u + axis] = (float)b21;
  out[4u * 4u + axis] = (float)(t.base + t.t0);
  out[5u * 4u + axis] = (float)(b2 + t.t0);
  out[6u * 4u + axis] = (float)(b1 + t.t0);
  out[7u * 4u + axis] = (float)(b21 + t.t0);
}

BOX_CULL_INLINE void corners_axis(float out[BOX_CULL_CORNER_FLOATS],
                                  const float min[3], const float extent[3],
                                  const float matrix[16], x87_real k,
                                  unsigned axis, unsigned spills) {
  const AxisTerms t = axis_terms(min, extent, matrix, axis, spills);
  if (zero_product_is_inert(t, k)) {
    inert_zero_axis(out, axis, t);
  } else {
    guest_order_axis(out, axis, t, k);
  }
}

void box_cull_corners(float out[BOX_CULL_CORNER_FLOATS], const float min[3],
                      const float extent[3], const float matrix[16],
                      float zero) {
  const x87_real k = zero;
  corners_axis(out, min, extent, matrix, k, 0u, kSpillsX);
  corners_axis(out, min, extent, matrix, k, 1u, kSpillsY);
  corners_axis(out, min, extent, matrix, k, 2u, kSpillsZW);
  corners_axis(out, min, extent, matrix, k, 3u, kSpillsZW);
}

void box_cull_corners_guest_order(float out[BOX_CULL_CORNER_FLOATS],
                                  const float min[3], const float extent[3],
                                  const float matrix[16], float zero) {
  const x87_real k = zero;
  guest_order_axis(out, 0u, axis_terms(min, extent, matrix, 0u, kSpillsX), k);
  guest_order_axis(out, 1u, axis_terms(min, extent, matrix, 1u, kSpillsY), k);
  guest_order_axis(out, 2u, axis_terms(min, extent, matrix, 2u, kSpillsZW), k);
  guest_order_axis(out, 3u, axis_terms(min, extent, matrix, 3u, kSpillsZW), k);
}

/* The sign bit of the guest's 32-bit spill of `value`. */
static unsigned spilled_sign(x87_real value) {
  const float narrowed = (float)value;
  uint32_t bits;
  memcpy(&bits, &narrowed, sizeof bits);
  return bits >> 31;
}

unsigned box_cull_corner_code_extended(const float corner[4]) {
  const x87_real neg_w = -(x87_real)corner[3];
  unsigned code = 0u;
  for (unsigned axis = 0; axis < 3u; axis++) {
    code |= spilled_sign(neg_w - corner[axis]) << (2u * axis);
    code |= spilled_sign(neg_w + corner[axis]) << (2u * axis + 1u);
  }
  return code;
}

/* box_cull_corner_code's order holds under round-to-nearest only: rounding
   down makes x - x come out -0. */
_Static_assert((X86P_X87_CW_INIT & 0x0c00u) == 0u,
               "the guest's control word rounds to nearest");

/* A float's bits as an integer ordered like the floats, with -0 just below
   +0: the sign magnitude of a negative float becomes a two's-complement
   value. */
static int32_t order_key(uint32_t bits) {
  return (int32_t)(bits ^ ((uint32_t)((int32_t)bits >> 31) >> 1));
}

static int is_finite_bits(uint32_t bits) {
  return (bits & 0x7fffffffu) < 0x7f800000u;
}

/* For finite floats the sign of the guest's rounded a - b is key(a) <
   key(b): rounding keeps a nonzero result's sign, floats' difference is zero
   only when exact -- it cannot underflow the extended range -- and an exact
   zero is +0 except -0 - +0, the one equal pair the order puts apart. a + b
   is a - (-b), zeros included. */
BOX_CULL_INLINE unsigned finite_corner_code(const uint32_t bits[4]) {
  const int32_t neg_w = order_key(bits[3] ^ 0x80000000u);
  unsigned code = 0u;
  for (unsigned axis = 0; axis < 3u; axis++) {
    code |= (unsigned)(neg_w < order_key(bits[axis])) << (2u * axis);
    code |= (unsigned)(neg_w < order_key(bits[axis] ^ 0x80000000u))
            << (2u * axis + 1u);
  }
  return code;
}

BOX_CULL_INLINE unsigned all_finite(const uint32_t *bits, unsigned count) {
  unsigned finite = 1u;
  for (unsigned i = 0; i < count; i++)
    finite &= (unsigned)is_finite_bits(bits[i]);
  return finite;
}

BOX_CULL_INLINE unsigned corner_code(const float corner[4]) {
  uint32_t bits[4];
  memcpy(bits, corner, sizeof bits);
  return all_finite(bits, 4u) ? finite_corner_code(bits)
                              : box_cull_corner_code_extended(corner);
}

unsigned box_cull_corner_code(const float corner[4]) {
  return corner_code(corner);
}

BoxCullVerdict box_cull_classify(const float corners[BOX_CULL_CORNER_FLOATS]) {
  /* The guest's first test reads the w words as integers. */
  uint32_t behind = 1u;
  for (unsigned c = 0; c < BOX_CULL_CORNERS; c++) {
    uint32_t bits;
    memcpy(&bits, &corners[c * 4u + 3u], sizeof bits);
    behind &= bits >> 31;
  }
  if (behind) {
    return kBoxCullOutside;
  }
  /* Boxes are finite but for a broken matrix: decide them all without a
     branch per corner, and a box with any non-finite value corner by
     corner. */
  uint32_t bits[BOX_CULL_CORNER_FLOATS];
  memcpy(bits, corners, sizeof bits);
  unsigned inside_all = 0x3fu;
  unsigned inside_any = 0u;
  if (all_finite(bits, BOX_CULL_CORNER_FLOATS)) {
    for (unsigned c = 0; c < BOX_CULL_CORNERS; c++) {
      const unsigned code = finite_corner_code(&bits[c * 4u]);
      inside_all &= code;
      inside_any |= code;
    }
  } else {
    for (unsigned c = 0; c < BOX_CULL_CORNERS; c++) {
      const unsigned code = corner_code(&corners[c * 4u]);
      inside_all &= code;
      inside_any |= code;
    }
  }
  if (inside_any != 0x3fu) {
    return kBoxCullOutside;
  }
  return inside_all == 0x3fu ? kBoxCullInside : kBoxCullUndecided;
}

/* A scaled corner's code: the sign of the guest's rounded -w - v and -w + v
   is exactly whether -w < v and -w < -v, as box_cull_corner_code's order
   says for floats; v here is a double holding the guest's value exactly. */
static unsigned scaled_corner_code(double neg_w, const double v[3]) {
  unsigned code = 0u;
  for (unsigned axis = 0; axis < 3u; axis++) {
    code |= (unsigned)(neg_w < v[axis]) << (2u * axis);
    code |= (unsigned)(neg_w < -v[axis]) << (2u * axis + 1u);
  }
  return code;
}

BoxCullVerdict box_cull_guard_band(const float corners[BOX_CULL_CORNER_FLOATS],
                                   BoxCullGuardBand guard) {
  uint32_t bits[BOX_CULL_CORNER_FLOATS];
  uint32_t scale_bits;
  memcpy(bits, corners, sizeof bits);
  memcpy(&scale_bits, &guard.scale, sizeof scale_bits);
  if (!is_finite_bits(scale_bits) ||
      !all_finite(bits, BOX_CULL_CORNER_FLOATS)) {
    return kBoxCullUndecided;
  }
  if (guard.scale == guard.one) {
    return kBoxCullCrossesGuardBand;
  }
  const double scale = guard.scale;
  unsigned inside_all = 0x3fu;
  for (unsigned c = 0; c < BOX_CULL_CORNERS; c++) {
    const float *corner = &corners[c * 4u];
    const float z = (float)(scale * corner[2]);
    uint32_t z_bits;
    memcpy(&z_bits, &z, sizeof z_bits);
    if (!is_finite_bits(z_bits)) {
      return kBoxCullUndecided;
    }
    const double v[3] = {scale * corner[0], scale * corner[1], z};
    inside_all &= scaled_corner_code(-(double)corner[3], v);
  }
  return inside_all == 0x3fu ? kBoxCullInsideGuardBand
                             : kBoxCullCrossesGuardBand;
}

/*
 * The bounded verdict. Every quantity classify and the guard band take a sign
 * of -- w, w + v, w - v, and the same with v scaled -- is linear in the
 * corner, so over a box's eight corners it spans its value at the centre plus
 * and minus the sum of its coefficients' magnitudes times the half extents.
 * The coefficients and their magnitudes come from the matrix alone and are
 * prepared once for it.
 *
 * THE BOUND, with u = 2^-24 and S the sum of the magnitudes of every product
 * (|min| + |extent| per axis) and of the translation. A guest corner is its
 * axis's base plus up to three extent terms, every product of two floats
 * exact in either format; its error against the real sum is under 5u S for
 * the spills and the final float, the extended adds' 2^-64 steps, and u S
 * more where the band spills a scaled z: under 8u S. Here the centre, the half
 * extents, the coefficients, the products and the adds are floats, under 17u
 * S together. The two lie within 25u S of each other; 32u S = 2^-19 S is
 * used, plus 2^-120 for whatever lands among the subnormals. Beyond 2^100 a
 * float could overflow, and the bound is not claimed.
 */
#define BOX_CULL_BOUND_SCALE 0x1p-19f
#define BOX_CULL_BOUND_FLOOR 0x1p-120f
#define BOX_CULL_BOUND_LIMIT (0x1p100f * BOX_CULL_BOUND_SCALE)

namespace {

using Lanes = BoxCullLanes;
using LaneMask = decltype(Lanes{} < Lanes{});

BOX_CULL_INLINE bool all_lanes(LaneMask mask) {
  return (mask[0] & mask[1] & mask[2] & mask[3]) != 0;
}

BOX_CULL_INLINE bool any_lane(LaneMask mask) {
  return (mask[0] | mask[1] | mask[2] | mask[3]) != 0;
}

BOX_CULL_INLINE Lanes sizes(Lanes value) {
  return (Lanes)((LaneMask)value & 0x7fffffff);
}

/* The planes of `matrix` with x, y and z scaled by `scale`. */
BOX_CULL_INLINE void prepare_planes(BoxCullPlanes *planes,
                                    const float matrix[16], float scale) {
  for (unsigned row = 0; row < 4u; row++) {
    BoxCullPlanes::Row *r = &planes->rows[row];
    Lanes v;
    memcpy(&v, &matrix[row * 4u], sizeof v);
    const Lanes w = {v[3], v[3], v[3], v[3]};
    v[3] = 0.0f;
    v *= scale;
    r->plus = w + v;
    r->minus = w - v;
    r->plus_size = sizes(r->plus);
    r->minus_size = sizes(r->minus);
    r->magnitude = (sizes(w) + sizes(v)) * BOX_CULL_BOUND_SCALE;
  }
}

/* Over the corners, per lane, the lesser of the two planes' least values and
   the lesser of their greatest, and the bound on either's distance from the
   guest's. */
struct Span {
  Lanes low, high, bound;
};

struct Box {
  float centre[3], half[3], magnitude[3];
};

BOX_CULL_INLINE Span span_of(const BoxCullPlanes &planes, const Box &box) {
  const BoxCullPlanes::Row *row = planes.rows;
  Lanes plus = row[3].plus, minus = row[3].minus;
  Lanes bound = row[3].magnitude + BOX_CULL_BOUND_FLOOR;
  Lanes plus_size = {}, minus_size = {};
  for (unsigned axis = 0; axis < 3u; axis++) {
    plus += row[axis].plus * box.centre[axis];
    minus += row[axis].minus * box.centre[axis];
    plus_size += row[axis].plus_size * box.half[axis];
    minus_size += row[axis].minus_size * box.half[axis];
    bound += row[axis].magnitude * box.magnitude[axis];
  }
  const Lanes plus_low = plus - plus_size, minus_low = minus - minus_size;
  const Lanes plus_high = plus + plus_size, minus_high = minus + minus_size;
  return {plus_low < minus_low ? plus_low : minus_low,
          plus_high < minus_high ? plus_high : minus_high, bound};
}

} // namespace

void box_cull_prepare(BoxCullFrustum *frustum, const float matrix[16],
                      BoxCullGuardBand guard, float zero) {
  memcpy(frustum->matrix, matrix, sizeof frustum->matrix);
  frustum->guard = guard;
  frustum->zero = zero;
  frustum->answers = zero == 0.0f;
  prepare_planes(&frustum->planes, matrix, 1.0f);
  prepare_planes(&frustum->band, matrix, guard.scale);
}

static Box box_from(const float bounds[6]) {
  Box box;
  for (unsigned axis = 0; axis < 3u; axis++) {
    const float low = bounds[axis], extent = bounds[3u + axis] - low;
    box.centre[axis] = (low + bounds[3u + axis]) * 0.5f;
    box.half[axis] = fabsf(extent) * 0.5f;
    box.magnitude[axis] = fabsf(low) + fabsf(extent);
  }
  return box;
}

bool box_cull_sweep_outside(const BoxCullFrustum *frustum,
                            const float bounds[6], const float sweep[4]) {
  const BoxCullPlanes &planes = frustum->planes;
  const Box box = box_from(bounds);
  for (unsigned side = 0; side < 2u; side++) {
    const Lanes BoxCullPlanes::Row::*at =
        side ? &BoxCullPlanes::Row::minus : &BoxCullPlanes::Row::plus;
    const Lanes BoxCullPlanes::Row::*size =
        side ? &BoxCullPlanes::Row::minus_size : &BoxCullPlanes::Row::plus_size;
    const float sign = side ? -1.0f : 1.0f;
    /* The furthest in any corner gets, there or at the path's end. */
    Lanes high = planes.rows[3].*at;
    for (unsigned axis = 0; axis < 3u; axis++) {
      high += planes.rows[axis].*at * box.centre[axis] +
              planes.rows[axis].*size * box.half[axis];
    }
    for (unsigned lane = 0; lane < 4u; lane++) {
      const float along = sweep[3] + (lane < 3u ? sign * sweep[lane] : 0.0f);
      if (high[lane] + fmaxf(along, 0.0f) < 0.0f) {
        return true;
      }
    }
  }
  return false;
}

BoxCullVerdict box_cull_bounded_verdict(const BoxCullFrustum *frustum,
                                        const float bounds[6]) {
  if (!frustum->answers) {
    return kBoxCullUndecided;
  }
  const Box box = box_from(bounds);
  const Span span = span_of(frustum->planes, box);
  if (!all_lanes(span.bound <= BOX_CULL_BOUND_LIMIT)) {
    return kBoxCullUndecided;
  }
  /* Outside when some plane has every corner beyond it, or every w (lane 3)
     is negative; neither, when all of these are above their bound. */
  if (any_lane(span.high < -span.bound)) {
    return kBoxCullOutside;
  }
  if (!all_lanes(span.high > span.bound)) {
    return kBoxCullUndecided;
  }
  /* Lane 3 changes neither answer below: w is the mean of w + v and w - v, so
     it is positive where both are, and one of them is negative where it is. */
  if (all_lanes(span.low > span.bound)) {
    return kBoxCullInside;
  }
  if (!any_lane(span.low < -span.bound)) {
    return kBoxCullUndecided;
  }
  /* The box crosses the frustum: the guard band. */
  const Span band = span_of(frustum->band, box);
  if (!all_lanes(band.bound <= BOX_CULL_BOUND_LIMIT)) {
    return kBoxCullUndecided;
  }
  if (frustum->guard.scale == frustum->guard.one ||
      any_lane(band.low < -band.bound)) {
    return kBoxCullCrossesGuardBand;
  }
  return all_lanes(band.low > band.bound) ? kBoxCullInsideGuardBand
                                          : kBoxCullUndecided;
}

uint16_t box_cull_guard_band_status(uint16_t status, BoxCullGuardBand guard) {
  uint16_t codes = 0x0000; /* greater */
  if (guard.scale < guard.one) {
    codes = 0x0100; /* C0 */
  } else if (guard.scale == guard.one) {
    codes = 0x4000; /* C3 */
  }
  return (uint16_t)((status & ~kBoxCullGuardBandCodeMask) | codes);
}

} // namespace x2::native
