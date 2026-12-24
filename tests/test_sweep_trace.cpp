/*
 * sweep_trace.cpp against hand-worked sweeps: a unit sphere at the origin and
 * a triangle that the sweep carries by `move`. Each case names the feature the
 * sphere meets first (face, edge, corner) and its exact time.
 */
#include "sweep_trace.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

using namespace x2::native;

static int failures;

static void expect(const char *what, float got, float want) {
  if (std::fabs(got - want) > 1e-6f) {
    fprintf(stderr, "FAIL %s: got %.9g, want %.9g\n", what, (double)got,
            (double)want);
    failures++;
  }
}

static void expect_bool(const char *what, bool got, bool want) {
  expect(what, got ? 1.0f : 0.0f, want ? 1.0f : 0.0f);
}

/* A sweep of the triangle by (0, 0, z). */
static SweepState sweep_z(float z) {
  SweepState state;
  std::memset(&state, 0, sizeof state);
  state.move = {0.0f, 0.0f, z};
  state.length = std::fabs(z);
  state.inverse_length = 1.0f / state.length;
  state.direction = {0.0f, 0.0f, z < 0.0f ? -1.0f : 1.0f};
  return state;
}

static SweepQuery query_for(bool front, bool back) {
  SweepQuery query;
  std::memset(&query, 0, sizeof query);
  query.include_front = front;
  query.include_back = back;
  return query;
}

/* Above the sphere at height 5, its normal along +z; the origin projects
   inside it for a shift of zero. */
static SweepCorners above(float x) {
  return {
      {x - 4.0f, -4.0f, 5.0f}, {x + 4.0f, -4.0f, 5.0f}, {x + 0.0f, 4.0f, 5.0f}};
}

static void test_features() {
  const SweepState down = sweep_z(-8.0f);
  const SweepQuery both = query_for(true, true);
  expect("face at height 1", sweep_triangle_time(down, both, above(0.0f)),
         0.5f);
  expect("beside it", sweep_triangle_time(down, both, above(20.0f)), 1.0f);
  expect("too short a sweep",
         sweep_triangle_time(sweep_z(-3.0f), both, above(0.0f)), 1.0f);
  expect("moving away", sweep_triangle_time(sweep_z(8.0f), both, above(0.0f)),
         1.0f);

  /* The edge x = 0.6, z = 5 meets the sphere at height sqrt(1 - 0.36). */
  const SweepCorners edge = {
      {0.6f, -4.0f, 5.0f}, {9.0f, 0.0f, 5.0f}, {0.6f, 4.0f, 5.0f}};
  expect("edge a-c", sweep_triangle_time(down, both, edge), 4.2f / 8.0f);
  const SweepCorners edge_ab = {
      {0.6f, 4.0f, 5.0f}, {0.6f, -4.0f, 5.0f}, {9.0f, 0.0f, 5.0f}};
  expect("edge a-b", sweep_triangle_time(down, both, edge_ab), 4.2f / 8.0f);
  const SweepCorners edge_cb = {
      {9.0f, 0.0f, 5.0f}, {0.6f, 4.0f, 5.0f}, {0.6f, -4.0f, 5.0f}};
  expect("edge c-b", sweep_triangle_time(down, both, edge_cb), 4.2f / 8.0f);

  /* The corner (0.6, 0, 5) with the triangle pointing away from the axis. */
  const SweepCorners corner = {
      {0.6f, 0.0f, 5.0f}, {9.0f, -1.0f, 5.0f}, {9.0f, 1.0f, 5.0f}};
  expect("corner a", sweep_triangle_time(down, both, corner), 4.2f / 8.0f);
}

static void test_sides() {
  const SweepState down = sweep_z(-8.0f);
  expect("carried against its normal, front refused",
         sweep_triangle_time(down, query_for(false, true), above(0.0f)), 0.5f);
  expect("carried against its normal, back refused",
         sweep_triangle_time(down, query_for(true, false), above(0.0f)), 1.0f);
  SweepCorners turned = above(0.0f);
  std::swap(turned.b, turned.c);
  expect("turned over, back refused",
         sweep_triangle_time(down, query_for(true, false), turned), 0.5f);
  expect("turned over, front refused",
         sweep_triangle_time(down, query_for(false, true), turned), 1.0f);
}

static void test_surface() {
  SweepQuery query = query_for(true, true);
  query.surface_required = 0x3u;
  query.surface_refused = 0x4u;
  expect_bool("every required bit", sweep_tests_surface(query, 0xbu), true);
  expect_bool("one required bit missing", sweep_tests_surface(query, 0x9u),
              false);
  expect_bool("a refused bit", sweep_tests_surface(query, 0x7u), false);
}

static void test_unit_corners() {
  SweepState state = sweep_z(-1.0f);
  const float rows[12] = {2, 0, 0, 0, 3, 0, 0, 0, 4, 10, 20, 30};
  std::memcpy(state.to_unit, rows, sizeof rows);
  SweepTriangle triangle;
  std::memset(&triangle, 0, sizeof triangle);
  triangle.b = {1.0f, 1.0f, 1.0f};
  const SweepCorners unit = sweep_unit_corners(state, triangle);
  expect("translated x", unit.a.x, 10.0f);
  expect("scaled x", unit.b.x, 12.0f);
  expect("scaled y", unit.b.y, 23.0f);
  expect("scaled z", unit.b.z, 34.0f);
}

/* A sweep from x = 0 to 10 with radius 1 past boxes near and off its line. */
static void test_box() {
  SweepState state;
  std::memset(&state, 0, sizeof state);
  state.box_min = {-1.0f, -1.0f, -1.0f};
  state.box_max = {11.0f, 6.0f, 1.0f};
  state.radius = 1.0f;
  state.slab_inverse[0] = 0.1f;
  state.slab_inverse[1] = 0.2f; /* to y = 5 */
  const float on_min[3] = {4.0f, 2.0f, -1.0f}, on_max[3] = {5.0f, 3.0f, 1.0f};
  expect_bool("on the line", sweep_misses_box(state, on_min, on_max), false);
  const float off_min[3] = {8.0f, 0.0f, -1.0f}, off_max[3] = {9.0f, 1.0f, 1.0f};
  expect_bool("inside the swept box, off the line",
              sweep_misses_box(state, off_min, off_max), true);
  state.box_only = 1u;
  expect_bool("the swept box alone", sweep_misses_box(state, off_min, off_max),
              false);
  const float out_min[3] = {4.0f, 2.0f, 2.0f}, out_max[3] = {5.0f, 3.0f, 3.0f};
  expect_bool("outside the swept box",
              sweep_misses_box(state, out_min, out_max), true);
}

/* The same sweep past one triangle; the words beside its corners are bits, not
   coordinates. */
static void test_triangle_box() {
  SweepState state;
  std::memset(&state, 0, sizeof state);
  state.box_min = {-1.0f, -1.0f, -1.0f};
  state.box_max = {11.0f, 6.0f, 1.0f};
  state.radius = 1.0f;
  state.slab_inverse[0] = 0.1f;
  state.slab_inverse[1] = 0.2f;
  const SweepTriangle on = {{4.0f, 2.0f, 0.0f}, 0xffffffffu,
                            {5.0f, 2.0f, 0.0f}, 0x7f800000u,
                            {4.0f, 3.0f, 0.0f}, 0xffffffffu};
  expect_bool("a triangle on the line", sweep_misses_triangle(state, on),
              false);
  const SweepTriangle around = {{-50.0f, -50.0f, 0.0f}, 0u,
                                {60.0f, -50.0f, 0.0f},  0u,
                                {0.0f, 90.0f, 0.0f},    0u};
  expect_bool("corners outside, the line inside",
              sweep_misses_triangle(state, around), false);
  const SweepTriangle off = {{8.0f, 0.0f, 0.0f}, 0u, {9.0f, 0.0f, 0.0f}, 0u,
                             {9.0f, 1.0f, 0.0f}, 0u};
  expect_bool("a triangle off the line", sweep_misses_triangle(state, off),
              true);
  const SweepTriangle above = {{4.0f, 2.0f, 2.0f}, 0u, {5.0f, 2.0f, 2.0f}, 0u,
                               {4.0f, 3.0f, 1.5f}, 0u};
  expect_bool("a triangle above the swept box",
              sweep_misses_triangle(state, above), true);
}

static void test_child_order() {
  SweepState state;
  std::memset(&state, 0, sizeof state);
  SweepNode node;
  std::memset(&node, 0, sizeof node);
  node.min[1] = 2.0f;
  node.max[1] = 6.0f;
  float split = 0.0f;
  state.start[1] = 1.0f;
  expect_bool("below", sweep_visits_low_child(state, node, 1u, &split), true);
  expect("its split", split, -2.0f);
  state.start[1] = 2.0f;
  expect_bool("level", sweep_visits_low_child(state, node, 1u, &split), false);
}

int main() {
  test_features();
  test_sides();
  test_surface();
  test_unit_corners();
  test_box();
  test_triangle_box();
  test_child_order();
  if (failures == 0) {
    puts("sweep_trace: all cases match");
  }
  return failures ? 1 : 0;
}
