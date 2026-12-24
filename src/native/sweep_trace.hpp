/*
 * sweep_trace.hpp -- XMen2.exe's swept-sphere trace against a collision mesh
 * (0x005fd0f0) as host arithmetic, in the guest's x87 operation order and
 * 32-bit spills (x87_exact.h).
 *
 * Characters move, stand on the ground and look for each other through this
 * trace, so its cost follows the number of fighters. It walks the mesh's box
 * tree (0x00600020, culled by 0x00600160) and tests each triangle of the
 * leaves it reaches (0x005fd1e0) against the sphere (0x005fd7e0). Both tests
 * only read; what a hit does stays the guest's.
 *
 * The layouts are the guest's own bytes, read in place.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace x2::native {

struct SweepVec3 {
  float x, y, z;
};

/* What the caller asked for (the trace's `query`). */
struct SweepQuery {
  uint8_t unused_00[0x28];
  uint32_t surface_required; /* every bit must be on the node or triangle */
  uint32_t surface_refused;  /* none may be */
  uint32_t shape;            /* kSweepShapeSphere and three others */
  uint8_t include_back;      /* triangles the sweep meets from behind */
  uint8_t include_front;     /* and from the front */
};
static_assert(offsetof(SweepQuery, surface_required) == 0x28);
static_assert(offsetof(SweepQuery, include_front) == 0x35);

constexpr uint32_t kSweepShapeSphere = 1u;

/* The trace's working state, built by 0x00600340 and changed by every hit. */
struct SweepState {
  uint32_t query, mesh, shape_ops;
  SweepVec3 box_min, box_max; /* the swept box, mesh space */
  float radius;
  uint8_t unused_28[0x44 - 0x28];
  float start[3];
  uint8_t unused_50[0x64 - 0x50];
  float to_unit[12]; /* mesh space to the space where the sphere is unit */
  uint8_t unused_94[0x158 - 0x94];
  SweepVec3 move; /* the mesh's motion past the unit sphere at the origin */
  float length;
  float inverse_length;
  SweepVec3 direction;
  uint8_t done;
  uint8_t unused_179[3];
  uint8_t box_only; /* the swept box is the whole test for a node */
  uint8_t unused_17d[3];
  float slab_origin[3];
  uint8_t unused_18c[0x1a4 - 0x18c];
  float slab_inverse[3];
};
static_assert(offsetof(SweepState, box_min) == 0x0c);
static_assert(offsetof(SweepState, radius) == 0x24);
static_assert(offsetof(SweepState, start) == 0x44);
static_assert(offsetof(SweepState, to_unit) == 0x64);
static_assert(offsetof(SweepState, move) == 0x158);
static_assert(offsetof(SweepState, direction) == 0x16c);
static_assert(offsetof(SweepState, done) == 0x178);
static_assert(offsetof(SweepState, box_only) == 0x17c);
static_assert(offsetof(SweepState, slab_origin) == 0x180);
static_assert(offsetof(SweepState, slab_inverse) == 0x1a4);

struct SweepNode {
  float min[3];
  uint32_t surface_any; /* tested against surface_refused */
  float max[3];
  uint32_t surface_all; /* tested against surface_required */
};
static_assert(sizeof(SweepNode) == 0x20);

struct SweepTriangle {
  SweepVec3 a;
  uint32_t unused_0c;
  SweepVec3 b;
  uint32_t surface;
  SweepVec3 c;
  uint32_t unused_2c;
};
static_assert(sizeof(SweepTriangle) == 0x30);

/* 0x00600160: whether the sweep cannot reach the node's box. */
bool sweep_misses_box(const SweepState &state, const float min[3],
                      const float max[3]);

/* Whether the sweep cannot reach the triangle, by the test its node's box had
   to pass. The guest has no such test: it puts every triangle of a node it
   reaches through 0x005fd7e0, where most of them are too far away. */
bool sweep_misses_triangle(const SweepState &state,
                           const SweepTriangle &triangle);

/* The corners 0x005fd7e0 is given: the mesh triangle carried into unit space.
 */
struct SweepCorners {
  SweepVec3 a, b, c;
};
SweepCorners sweep_unit_corners(const SweepState &state,
                                const SweepTriangle &triangle);

/* Whether the triangle's surface bits let this query test it. */
bool sweep_tests_surface(const SweepQuery &query, uint32_t surface);

/* 0x005fd7e0: the fraction of the sweep at which the unit sphere touches the
   triangle; 1 where it does not. */
float sweep_triangle_time(const SweepState &state, const SweepQuery &query,
                          const SweepCorners &triangle);

/* 0x00600020's choice at a node: which half the start lies nearer, as the
   sign of the unrounded sum. `*split` is the float it leaves behind. */
bool sweep_visits_low_child(const SweepState &state, const SweepNode &node,
                            unsigned axis, float *split);

} // namespace x2::native
