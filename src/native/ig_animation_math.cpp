/* ig_animation_math.hpp has the contract. */
#include "ig_animation_math.hpp"

#include "x87_exact.h"

#include <cmath>
#include <cstddef>

namespace x2::native {
namespace {

/* Above this distance from 1 the blend is spherical (0x1002c84c). */
constexpr float kLinearBelow = 0.0799999982f;
/* The smallest w a point is divided by (0x1002c62c). */
constexpr float kSmallestW = 4.99999999e-07f;

struct Weights {
  float from, to;
};

/* The guest's fit of sin((1-t)a)/sin a and sin(ta)/sin a in t and the cosine,
   with the constants of 0x1002c7cc..0x1002c848. */
Weights spherical_weights(float c, float t) {
  const x87_real c2 = (x87_real)c * c;
  const x87_real c3 = (x87_real)c * c2;
  const x87_real t2 = (x87_real)t * t;
  const x87_real t3 = (x87_real)t * t2;
  const x87_real c3t = c3 * t;
  const float t2c = (float)(t2 * c);
  const float t2c2 = (float)(t2 * c2);
  const float t2c3 = (float)(t2 * c3);
  const float t3c = (float)(t3 * c);
  const float t3c2 = (float)(t3 * c2);
  const float t3c3 = (float)(t3 * c3);

  x87_real from = (c2 * 0.932855904f - (x87_real)c * 1.67769766f) * t;
  from -= c3t * 0.301663756f;
  from += (x87_real)t2c * 2.26251626f;
  from += (x87_real)t * 0.0465055406f;
  from -= (x87_real)t2c2 * 1.13500059f;
  from += (x87_real)t2c3 * 0.355032355f;
  from -= t2 * 1.48254812f;
  from -= (x87_real)t3c * 0.584818542f;
  from += (x87_real)t3c2 * 0.202144668f;
  from -= (x87_real)t3c3 * 0.0533686206f;
  from += t3 * 0.436042517f;
  from += (x87_real)c * 0.0039327261f;
  from -= c2 * 0.00403263187f;
  from += c3 * 0.00146585365f;
  from += 0.99863404f;

  x87_real to = (c2 * 0.730710685f - (x87_real)c * 1.09287894f) * t;
  to -= c3t * 0.248294786f;
  to += (x87_real)t2c * 0.508060098f;
  to += (x87_real)t * 1.61046302f;
  to -= (x87_real)t2c2 * 0.528565109f;
  to += (x87_real)t2c3 * 0.194925562f;
  to -= t2 * 0.17442055f;
  to += (x87_real)t3c * 0.58481884f;
  to -= (x87_real)t3c2 * 0.202145636f;
  to += (x87_real)t3c3 * 0.0533692576f;
  to -= t3 * 0.436042488f;
  to += (x87_real)c * 0.00393273169f;
  to -= c2 * 0.0040326342f;
  to += c3 * 0.00146585039f;
  to -= 0.00136594765f;
  return {(float)from, (float)to};
}

void divide_by_w(float *point, x87_real w) {
  if (w == 1.0f) {
    return;
  }
  if (std::fabs((float)w) < kSmallestW) {
    w = kSmallestW;
  }
  const x87_real scale = 1.0f / w;
  for (unsigned i = 0; i < 3u; i++) {
    point[i] = (float)(scale * point[i]);
  }
}

} // namespace

void ig_quaternion_slerp(float *out, float t, const float *from,
                         const float *to) {
  const x87_real cosine = (x87_real)from[0] * to[0] +
                          (x87_real)from[2] * to[2] +
                          (x87_real)from[1] * to[1] + (x87_real)to[3] * from[3];
  float c = (float)cosine;
  float near[4] = {to[0], to[1], to[2], to[3]};
  if (cosine < 0.0f) { /* the other way round is shorter */
    for (float &element : near) {
      element = -element;
    }
    c = -c;
  }
  Weights weight;
  if ((x87_real)1.0f - c > kLinearBelow) {
    weight = spherical_weights(c, t);
  } else {
    weight = {(float)((x87_real)1.0f - t), t};
  }
  for (unsigned i = 0; i < 4u; i++) {
    out[i] = (float)((x87_real)from[i] * weight.from +
                     (x87_real)near[i] * weight.to);
  }
}

void ig_quaternion_matrix(float *matrix, const float *quaternion) {
  const float x = quaternion[0];
  const float y = quaternion[1];
  const float z = quaternion[2];
  const float w = quaternion[3];
  const x87_real x2 = (x87_real)x + x;
  const x87_real y2 = (x87_real)y + y;
  const float z2 = (float)((x87_real)z + z);
  const float wx = (float)(x2 * w);
  const float wy = (float)(y2 * w);
  const float wz = (float)((x87_real)z2 * w);
  const float xx = (float)(x2 * x);
  const float xy = (float)(y2 * x);
  const float xz = (float)((x87_real)z2 * x);
  const x87_real yy = y2 * y;
  const x87_real yz = (x87_real)z2 * y;
  const x87_real zz = (x87_real)z2 * z;
  matrix[0] = (float)(1.0f - (zz + yy));
  matrix[1] = (float)((x87_real)xy - wz);
  matrix[2] = (float)((x87_real)xz + wy);
  matrix[4] = (float)((x87_real)xy + wz);
  matrix[5] = (float)(1.0f - (zz + xx));
  matrix[6] = (float)(yz - wx);
  matrix[8] = (float)((x87_real)xz - wy);
  matrix[9] = (float)(yz + wx);
  matrix[10] = (float)(1.0f - (yy + xx));
}

void ig_transform_point(float *out, const float *point, const float *matrix) {
  const x87_real x = point[0];
  const x87_real y = point[1];
  const x87_real z = point[2];
  out[0] = (float)(z * matrix[8] + y * matrix[4] + x * matrix[0] + matrix[12]);
  out[1] = (float)(z * matrix[9] + y * matrix[5] + x * matrix[1] + matrix[13]);
  out[2] = (float)(z * matrix[10] + y * matrix[6] + x * matrix[2] + matrix[14]);
  divide_by_w(out, z * matrix[11] + y * matrix[7] + x * matrix[3] + matrix[15]);
}

void ig_transform_points(float *out, const float *points, uint32_t count,
                         const float *matrix) {
  for (uint32_t i = 0; i < count; i++) {
    const x87_real x = points[i * 3u];
    const x87_real y = points[i * 3u + 1u];
    const x87_real z = points[i * 3u + 2u];
    float *at = out + (size_t)i * 3u;
    /* The last two sums take z before y here, unlike the single point's. */
    at[0] = (float)(z * matrix[8] + y * matrix[4] + x * matrix[0] + matrix[12]);
    at[1] = (float)(z * matrix[9] + y * matrix[5] + x * matrix[1] + matrix[13]);
    at[2] =
        (float)(x * matrix[2] + z * matrix[10] + y * matrix[6] + matrix[14]);
    divide_by_w(at,
                x * matrix[3] + z * matrix[11] + y * matrix[7] + matrix[15]);
  }
}

} // namespace x2::native
