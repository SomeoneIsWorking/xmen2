/* ig_animation_math.cpp against known geometry: blends between turns whose
   answer is a turn too, the matrix of a quarter turn, and points through an
   affine and a projective matrix. */
#include "ig_animation_math.hpp"

#include <cmath>
#include <cstdio>

using namespace x2::native;

static int failures;

static void expect_all(const char *what, const float *got, const double *want,
                       unsigned count, double within) {
  for (unsigned i = 0; i < count; i++) {
    if (!(std::fabs(got[i] - want[i]) <= within)) {
      fprintf(stderr, "FAIL %s [%u]: got %.9g, want %.9g\n", what, i,
              (double)got[i], want[i]);
      failures++;
    }
  }
}

static void turn_z(double angle, float *out, double sign) {
  out[0] = out[1] = 0.0f;
  out[2] = (float)(sign * std::sin(angle / 2));
  out[3] = (float)(sign * std::cos(angle / 2));
}

static void test_slerp() {
  /* The guest's polynomial follows the sines to about a thousandth. */
  float from[4];
  float to[4];
  float out[4];
  turn_z(0.0, from, 1.0);
  turn_z(2.0, to, 1.0);
  ig_quaternion_slerp(out, 0.25f, from, to);
  const double quarter[4] = {0, 0, std::sin(0.25), std::cos(0.25)};
  expect_all("a quarter of the way", out, quarter, 4, 2e-3);
  turn_z(2.0, to, -1.0);
  ig_quaternion_slerp(out, 0.25f, from, to);
  expect_all("the shorter way round", out, quarter, 4, 2e-3);
  turn_z(0.2, to, 1.0);
  ig_quaternion_slerp(out, 0.5f, from, to);
  const double middle[4] = {0, 0, to[2] * 0.5, 0.5 + to[3] * 0.5};
  expect_all("close turns blend straight", out, middle, 4, 1e-7);
  ig_quaternion_slerp(from, 0.5f, from, to);
  expect_all("into its own start", from, middle, 4, 1e-7);
}

static void test_matrix() {
  float turn[4];
  turn_z(std::acos(-1.0) / 2, turn, 1.0);
  float matrix[16];
  for (float &element : matrix) {
    element = 7.0f;
  }
  ig_quaternion_matrix(matrix, turn);
  const double want[16] = {0, -1, 0, 7, 1, 0, 0, 7, 0, 0, 1, 7, 7, 7, 7, 7};
  expect_all("a quarter turn about z", matrix, want, 16, 1e-6);
}

static void test_points() {
  const float affine[16] = {2, 0, 0, 0, 0, 3, 0, 0, 0, 0, 4, 0, 10, 20, 30, 1};
  const float point[3] = {1, 2, 3};
  float out[3];
  ig_transform_point(out, point, affine);
  const double moved[3] = {12, 26, 42};
  expect_all("scaled and moved", out, moved, 3, 0);
  /* w = z: a perspective divide by 3. */
  const float perspective[16] = {3, 0, 0, 0, 0, 3, 0, 0,
                                 0, 0, 3, 1, 0, 0, 0, 0};
  ig_transform_point(out, point, perspective);
  const double divided[3] = {1, 2, 3};
  expect_all("divided by w", out, divided, 3, 1e-6);

  float points[6] = {1, 2, 3, 0, 0, 0};
  ig_transform_points(points, points, 2, affine);
  const double both[6] = {12, 26, 42, 10, 20, 30};
  expect_all("an array in place", points, both, 6, 0);
}

int main() {
  test_slerp();
  test_matrix();
  test_points();
  if (failures == 0) {
    printf("ig_animation_math: all checks passed\n");
  }
  return failures ? 1 : 0;
}
