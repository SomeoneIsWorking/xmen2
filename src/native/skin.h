/*
 * skin.h -- libIGMath.dll's SSE vertex-skinning loops, as host arithmetic.
 *
 *   0x10022df0  blend: every vertex through `bones` matrices, each result
 *     scaled by that bone's weight and summed.
 *   0x10022e80  rigid: every vertex through the one matrix its index names.
 *
 * A matrix is 16 floats, four rows of four; a position is (x, y, z, w) and w
 * is not read. A vertex's transform is ((row0*x + row1*y) + row2*z) + row3,
 * lane by lane, and the blend's sum starts from +0 and adds each weighted
 * transform in bone order. The output is the result's x, y and z.
 *
 * EXACTNESS. The guest computes in SSE single precision, which is IEEE binary32
 * with round-to-nearest, and x86port executes those instructions as host
 * float arithmetic in the default environment. The loops below are that same
 * arithmetic in the same order, compiled with contraction off, so each result
 * is the one the translated guest instruction produces. One difference is
 * possible and is stated rather than hidden: where both operands of one
 * multiply or add are NaNs, which payload survives is the compiler's choice
 * of operand order here and the instruction's there.
 *
 * Each vertex is read, transformed and written before the next is read, as the
 * guest does, so an output that overlaps an input sees the same values.
 */
#pragma once

#include <cstdint>
#include <cstring>

namespace x2::native {

inline constexpr unsigned SKIN_MATRIX_FLOATS = 16u;
inline constexpr unsigned SKIN_POSITION_FLOATS = 4u;

/* x, y, z and a fourth lane that is computed and dropped, as the guest's
   registers hold them. Inline: a mesh is a loop over one of these. */
typedef float SkinLanes __attribute__((vector_size(16)));

inline SkinLanes skin_lanes(const float *from) {
  SkinLanes lanes;
  memcpy(&lanes, from, sizeof lanes);
  return lanes;
}

inline SkinLanes skin_transform(const float *matrix, const float position[4]) {
/* Contraction would fuse a multiply and an add into one rounding that the
   guest's mulps/addps pair does not make. */
#pragma STDC FP_CONTRACT OFF
  SkinLanes r = skin_lanes(matrix) * position[0];
  const SkinLanes y = skin_lanes(matrix + 4u) * position[1];
  const SkinLanes z = skin_lanes(matrix + 8u) * position[2];
  r = r + y;
  r = r + z;
  r = r + skin_lanes(matrix + 12u);
  return r;
}

/* One vertex of 0x10022df0: `bones` (index, weight) pairs, read from
   `indices` and `weights` in order, blended into out[0..2]. */
inline void skin_blend_vertex(float out[3], const float position[4],
                              const uint8_t *indices, const float *weights,
                              unsigned bones, const float *matrices) {
#pragma STDC FP_CONTRACT OFF
  SkinLanes sum = {0.0f, 0.0f, 0.0f, 0.0f};
  for (unsigned bone = 0; bone < bones; bone++) {
    const SkinLanes weighted =
        skin_transform(matrices + indices[bone] * SKIN_MATRIX_FLOATS,
                       position) *
        weights[bone];
    sum = sum + weighted;
  }
  memcpy(out, &sum, 3u * sizeof(float));
}

/* One vertex of 0x10022e80 through the matrix `index` names. */
inline void skin_rigid_vertex(float out[3], const float position[4],
                              uint8_t index, const float *matrices) {
  const SkinLanes sum =
      skin_transform(matrices + index * SKIN_MATRIX_FLOATS, position);
  memcpy(out, &sum, 3u * sizeof(float));
}

} // namespace x2::native
