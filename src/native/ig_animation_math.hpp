/*
 * ig_animation_math.hpp -- libIGMath's functions that turn sampled bones and
 * particles into placed ones: the quaternion blend, its rotation matrix and
 * the transform of points, in the guest's x87 order and 32-bit spills
 * (x87_exact.h).
 *
 * They run once or more per bone of every animated character, and per vertex
 * of every trail and beam, so their cost follows the number of fighters.
 */
#pragma once

#include <cstdint>

namespace x2::native {

/* igQuaternionf::slerp (0x1001d730): x, y, z, w. The guest's weights come
   from a polynomial, not from sines. `out` may be `from` or `to`. */
void ig_quaternion_slerp(float *out, float t, const float *from,
                         const float *to);

/* igQuaternionf::getRotationMatrix (0x1001d560): the nine rotation elements of
   a 4 x 4 row matrix, the other seven untouched. */
void ig_quaternion_matrix(float *matrix, const float *quaternion);

/* igVec3f::transformPoint (0x1001fc50): the row vector (x, y, z, 1) by
   `matrix`, divided by w unless w is 1. `out` may be `point`. */
void ig_transform_point(float *out, const float *point, const float *matrix);

/* igMatrix44f::transformPoints (0x1001c640): the same for an array, which may
   be transformed in place. */
void ig_transform_points(float *out, const float *points, uint32_t count,
                         const float *matrix);

} // namespace x2::native
