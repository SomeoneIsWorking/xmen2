/* sweep_trace.cpp -- see sweep_trace.hpp. */
#include "sweep_trace.hpp"

#include "vec3_math.hpp"
#include "x87_exact.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

/* Each product rounds before its sum, as on the x87; no fused multiply-add. */
#pragma STDC FP_CONTRACT OFF

namespace x2::native {
namespace {

using X87 = x87_real;

/* 0x0068117c: what the sphere tests answer for "never". */
constexpr float kNever = -1.0f;
/* 0x006a3d98 and 0x006a3d9c. */
constexpr float kGrazing = 1e-10f;
constexpr float kDegenerate = 1e-20f;
constexpr float kUnreachable = 1e30f;

/* The guest sums a vector product in one of these orders. */
X87 dot_zyx(const SweepVec3 &a, const SweepVec3 &b) {
  return ((X87)a.z * b.z + (X87)a.y * b.y) + (X87)a.x * b.x;
}
X87 dot_yzx(const SweepVec3 &a, const SweepVec3 &b) {
  return ((X87)a.y * b.y + (X87)a.z * b.z) + (X87)a.x * b.x;
}
X87 dot_xzy(const SweepVec3 &a, const SweepVec3 &b) {
  return ((X87)a.x * b.x + (X87)a.z * b.z) + (X87)a.y * b.y;
}
X87 dot_xyz(const SweepVec3 &a, const SweepVec3 &b) {
  return ((X87)a.x * b.x + (X87)a.y * b.y) + (X87)a.z * b.z;
}
X87 dot_yxz(const SweepVec3 &a, const SweepVec3 &b) {
  return ((X87)a.y * b.y + (X87)a.x * b.x) + (X87)a.z * b.z;
}

SweepVec3 add(const SweepVec3 &a, const SweepVec3 &b) {
  return {(float)((X87)a.x + b.x), (float)((X87)a.y + b.y),
          (float)((X87)a.z + b.z)};
}
SweepVec3 sub(const SweepVec3 &a, const SweepVec3 &b) {
  return {(float)((X87)a.x - b.x), (float)((X87)a.y - b.y),
          (float)((X87)a.z - b.z)};
}
SweepVec3 scale(const SweepVec3 &a, float s) {
  return {(float)((X87)a.x * s), (float)((X87)a.y * s), (float)((X87)a.z * s)};
}
SweepVec3 cross(const SweepVec3 &a, const SweepVec3 &b) {
  return {vec3_cross_term(a.y, b.z, a.z, b.y),
          vec3_cross_term(a.z, b.x, a.x, b.z),
          vec3_cross_term(a.x, b.y, a.y, b.x)};
}

/* The two spill patterns of `edge * s + base`: x stays in a register while y
   and z are stored between the product and the sum. */
SweepVec3 along(const SweepVec3 &edge, X87 s, const SweepVec3 &base) {
  const float y = (float)(edge.y * s);
  const float z = (float)(edge.z * s);
  return {(float)(edge.x * s + base.x), (float)((X87)y + base.y),
          (float)((X87)z + base.z)};
}

/* The shared end of both sphere tests: the entry time from the quadratic's
   half-b and discriminant, or kNever where the sweep ends first. */
X87 entry_time(float half_b, float discriminant, float limit) {
  if (discriminant < 0.0f) {
    return kNever;
  }
  const X87 end = (X87)half_b + limit;
  if (end <= 0 && !(end * end < discriminant)) {
    return kNever;
  }
  return -(std::sqrt((X87)discriminant) + half_b);
}

/* 0x005fe6d0: when the unit sphere, moving along the unit `direction` for
   `limit`, reaches the point. */
X87 reaches_point(const SweepVec3 &point, const SweepVec3 &direction,
                  float limit) {
  const X87 b = dot_yzx(direction, point);
  const float half_b = (float)b;
  if (b >= 0) {
    return kNever;
  }
  const X87 distance = dot_yzx(point, point);
  if (distance <= 1.0f) {
    return kNever;
  }
  const X87 b2 = (X87)half_b * half_b;
  const float discriminant = (float)((1.0f + b2) - distance);
  if (b2 <= discriminant) {
    return kNever;
  }
  return entry_time(half_b, discriminant, limit);
}

/* 0x005fe7b0: the same for a point moving by `motion`, whose length is not
   one: the sphere rolling along an edge's or the plane's projection. */
X87 reaches_moving(const SweepVec3 &point, const SweepVec3 &motion,
                   float limit) {
  const X87 b = dot_xyz(point, motion);
  float half_b = (float)b;
  if (b >= 0) {
    return kNever;
  }
  const float a = (float)dot_yzx(motion, motion);
  const float c = (float)(dot_yzx(point, point) - 1.0f);
  const float b2 = (float)((X87)half_b * half_b);
  if ((X87)c * a > b2 || a < kDegenerate) {
    return kNever;
  }
  const X87 inverse = (X87)1.0f / a;
  half_b = (float)(half_b * inverse);
  const float discriminant = (float)((b2 * inverse - c) * inverse);
  if ((X87)half_b * half_b <= discriminant) {
    return kNever;
  }
  return entry_time(half_b, discriminant, limit);
}

/* The sphere against the edge `edge` from `base`, whose end the sweep carries
   to `moved_base`; shortens `*time` where it touches the edge between its
   ends. The three edges sum their products in their own orders. */
struct EdgeSums {
  X87 near;    /* -edge . base */
  X87 far;     /* -edge . moved_base */
  X87 squared; /* edge . edge */
};
struct EdgeSpan {
  float near, far, inverse;
};

bool edge_in_reach(const EdgeSums &sums, EdgeSpan *span) {
  span->near = (float)sums.near;
  span->far = (float)sums.far;
  if (!(span->near > 0.0f) && !(span->far > 0.0f)) {
    return false;
  }
  if (!(span->near < sums.squared) && !(span->far < sums.squared)) {
    return false;
  }
  span->inverse = (float)(1.0f / sums.squared);
  return true;
}

void shorten_at_edge(X87 touched, const EdgeSpan &span, float slope,
                     float *time) {
  if (!(touched > 0)) {
    return;
  }
  const float at = (float)touched;
  const X87 along_edge = ((X87)slope * at + span.near) * span.inverse;
  if (along_edge > 0 && along_edge < 1.0f) {
    *time = at;
  }
}

void test_edge_from_a(const SweepVec3 &edge, const SweepVec3 &a,
                      const SweepVec3 &a_moved, const SweepVec3 &move,
                      float *time) {
  EdgeSpan span;
  if (!edge_in_reach(
          {-dot_zyx(edge, a), -dot_xzy(edge, a_moved), dot_xzy(edge, edge)},
          &span)) {
    return;
  }
  const SweepVec3 point = along(edge, (X87)span.inverse * span.near, a);
  const X87 slope = (X87)span.far - span.near;
  const SweepVec3 motion = along(edge, slope * span.inverse, move);
  shorten_at_edge(reaches_moving(point, motion, *time), span, (float)slope,
                  time);
}

void test_edge_from_c(const SweepVec3 &edge, const SweepVec3 &c,
                      const SweepVec3 &c_moved, const SweepVec3 &move,
                      float *time) {
  EdgeSpan span;
  if (!edge_in_reach(
          {-dot_yxz(edge, c), -dot_xzy(edge, c_moved), dot_zyx(edge, edge)},
          &span)) {
    return;
  }
  const SweepVec3 point = along(edge, (X87)span.inverse * span.near, c);
  const X87 slope = (X87)span.far - span.near;
  const SweepVec3 motion =
      add(scale(edge, (float)(slope * span.inverse)), move);
  shorten_at_edge(reaches_moving(point, motion, *time), span, (float)slope,
                  time);
}

/* The foot of the origin on the plane through `corner` spanned by the two
   orthogonal vectors, whose inverse squared lengths are given. */
SweepVec3 plane_foot(const SweepVec3 &corner, const SweepVec3 &u, float u_inv,
                     const SweepVec3 &v, float v_inv) {
  const SweepVec3 on_u = scale(u, (float)-(dot_zyx(u, corner) * u_inv));
  const SweepVec3 on_v = scale(v, (float)-(dot_zyx(v, corner) * v_inv));
  return add(add(on_u, on_v), corner);
}

/* Whether the sphere touches the plane at `*time` or earlier with the touching
   point inside the triangle, whose corners the sweep carries along. */
void test_face(const SweepVec3 &a, const SweepVec3 &b, const SweepVec3 &c,
               const SweepVec3 &c_moved, const SweepVec3 &edge_cb,
               const SweepVec3 &normal, const SweepVec3 &move, float *time) {
  const SweepVec3 across = cross(edge_cb, normal);
  const float edge_inv = (float)(1.0f / dot_zyx(edge_cb, edge_cb));
  const float across_inv = (float)(1.0f / dot_zyx(across, across));
  const SweepVec3 foot = plane_foot(c, edge_cb, edge_inv, across, across_inv);
  const SweepVec3 foot_moved =
      plane_foot(c_moved, edge_cb, edge_inv, across, across_inv);
  const SweepVec3 motion = sub(foot_moved, foot);
  const X87 touched = reaches_moving(foot, motion, *time);
  if (!(touched > 0)) {
    return;
  }
  const float at = (float)touched;
  const SweepVec3 contact = add(scale(motion, at), foot);
  const SweepVec3 carried = scale(move, at);
  const SweepVec3 to_a = sub(add(carried, a), contact);
  const SweepVec3 to_b = sub(add(carried, b), contact);
  const SweepVec3 to_c = sub(add(carried, c), contact);
  if (dot_zyx(normal, cross(to_a, to_b)) >= 0 &&
      dot_zyx(normal, cross(to_c, to_a)) >= 0 &&
      dot_zyx(normal, cross(to_b, to_c)) >= 0) {
    *time = at;
  }
}

} // namespace

bool sweep_misses_box(const SweepState &state, const float min[3],
                      const float max[3]) {
  const float box_min[3] = {state.box_min.x, state.box_min.y, state.box_min.z};
  const float box_max[3] = {state.box_max.x, state.box_max.y, state.box_max.z};
  for (unsigned i = 0; i < 3u; i++) {
    if (max[i] < box_min[i] || min[i] > box_max[i]) {
      return true;
    }
  }
  if (state.box_only) {
    return false;
  }
  float near = -kUnreachable;
  float far = kUnreachable;
  for (unsigned i = 0; i < 3u; i++) {
    const float inverse = state.slab_inverse[i];
    if (inverse == 0.0f) {
      continue;
    }
    const float low = (float)((X87)min[i] - state.radius);
    const float high = (float)((X87)max[i] + state.radius);
    const X87 at_high = ((X87)high - state.slab_origin[i]) * inverse;
    const float at_low = (float)(((X87)low - state.slab_origin[i]) * inverse);
    if (at_high < at_low) {
      far = at_low < far ? at_low : far;
      near = at_high > near ? (float)at_high : near;
    } else {
      far = at_high < far ? (float)at_high : far;
      near = at_low > near ? at_low : near;
    }
    if (far < 0.0f || near > 1.0f || far <= near) {
      return true;
    }
  }
  return false;
}

bool sweep_misses_triangle(const SweepState &state,
                           const SweepTriangle &triangle) {
  /* A corner and the word after it; the fourth lane is not looked at. */
  using Row = float __attribute__((vector_size(16)));
  const auto row = [](const SweepVec3 &corner) {
    Row value;
    std::memcpy(&value, &corner, sizeof value);
    return value;
  };
  const Row a = row(triangle.a);
  const Row b = row(triangle.b);
  const Row c = row(triangle.c);
  const Row low_ab = a < b ? a : b;
  const Row high_ab = a > b ? a : b;
  const Row low = low_ab < c ? low_ab : c;
  const Row high = high_ab > c ? high_ab : c;
  const auto outside = (high < row(state.box_min)) | (low > row(state.box_max));
  if ((outside[0] | outside[1] | outside[2]) != 0) {
    return true;
  }
  const float min[3] = {low[0], low[1], low[2]};
  const float max[3] = {high[0], high[1], high[2]};
  return sweep_misses_box(state, min, max);
}

float sweep_triangle_time(const SweepState &state, const SweepQuery &query,
                          const SweepCorners &triangle) {
  const auto &[a, b, c] = triangle;
  const SweepVec3 &move = state.move;
  const SweepVec3 edge_ac = sub(c, a);
  const SweepVec3 edge_ab = sub(b, a);
  const SweepVec3 normal = cross(edge_ab, edge_ac);

  const float approach = (float)dot_zyx(normal, move);
  if ((!query.include_front && approach > 0.0f) ||
      (!query.include_back && approach <= 0.0f)) {
    return 1.0f;
  }
  /* The plane stays further than the radius for the whole sweep. */
  const float before = (float)dot_xzy(normal, a);
  const X87 after = dot_zyx(normal, move) + before;
  if (after * before > 0) {
    const float after_stored = (float)after;
    const X87 squared = dot_xyz(normal, normal);
    if ((X87)before * before > squared &&
        (X87)after_stored * after_stored > squared) {
      return 1.0f;
    }
  }

  /* Corners; each hit shortens the sweep the next one is tested over. */
  float time = 1.0f;
  float limit = state.length;
  for (const SweepVec3 *corner : {&a, &b, &c}) {
    const X87 reached = reaches_point(*corner, state.direction, limit);
    if (reached > 0) {
      const X87 scaled = reached * state.inverse_length;
      time = (float)scaled;
      limit = (float)(scaled * state.length);
    }
  }

  const SweepVec3 a_moved = add(a, move);
  const SweepVec3 c_moved = add(c, move);
  const SweepVec3 edge_cb = sub(b, c);
  test_edge_from_a(edge_ac, a, a_moved, move, &time);
  test_edge_from_a(edge_ab, a, a_moved, move, &time);
  test_edge_from_c(edge_cb, c, c_moved, move, &time);
  if (std::fabs(approach) > kGrazing) {
    test_face(a, b, c, c_moved, edge_cb, normal, move, &time);
  }
  return time;
}

bool sweep_tests_surface(const SweepQuery &query, uint32_t surface) {
  return (surface & query.surface_required) == query.surface_required &&
         (surface & query.surface_refused) == 0u;
}

SweepCorners sweep_unit_corners(const SweepState &state,
                                const SweepTriangle &triangle) {
  const auto carry = [&state](const SweepVec3 &corner) {
    const float v[3] = {corner.x, corner.y, corner.z};
    return SweepVec3{vec3_affine_row(v, state.to_unit, 0u),
                     vec3_affine_row(v, state.to_unit, 1u),
                     vec3_affine_row(v, state.to_unit, 2u)};
  };
  return {carry(triangle.a), carry(triangle.b), carry(triangle.c)};
}

bool sweep_visits_low_child(const SweepState &state, const SweepNode &node,
                            unsigned axis, float *split) {
  const X87 start = state.start[axis];
  const X87 side = ((start + start) + node.min[axis]) - node.max[axis];
  *split = (float)side;
  return side < 0;
}

} // namespace x2::native
