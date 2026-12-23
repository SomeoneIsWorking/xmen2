/* trail_ribbon.hpp has the contract. */
#include "trail_ribbon.hpp"

#include <cmath>
#include <cstring>

namespace x2::native {
namespace {

constexpr float kHalf = 0.5f;
constexpr float kSixth = 0.16666667f;
constexpr float kShortest2 = 0.0001f;
constexpr int kSteps = 4;

struct Vec3 {
  float x, y, z;
};

float at(const TrailCurve &curve, x87_real first, float t) {
  return (float)((first * curve.a + curve.b) * t + curve.c);
}

float held(const TrailHeldCurve &held, float t) {
  const float value = at(held.curve, t, t);
  if (value < held.least) {
    return held.least;
  }
  return value > held.most ? held.most : value;
}

/* A cast of what a float cannot hold is undefined here and 0 in the guest's
   low byte; only a value of no number gets this far. */
uint32_t byte_of(float value) {
  const x87_real scaled = (x87_real)value * 255.0f;
  return scaled == scaled ? (uint32_t)(int32_t)scaled & 0xffu : 0u;
}

uint32_t packed_colour(const Trail &trail, x87_real wide, float t) {
  float part[4];
  for (int i = 0; i < 4; i++) {
    /* The guest works its bytes out from the top one down, and only the first
       it reads has the progress at full width. */
    const float value = at(*trail.colour[i], i == 3 ? wide : (x87_real)t, t);
    part[i] = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
  }
  if (trail.colour_times_alpha) {
    for (int i = 0; i < 3; i++) {
      part[i] = (float)((x87_real)part[i] * part[3]);
    }
  }
  return byte_of(part[3]) << 24 | byte_of(part[2]) << 16 |
         byte_of(part[1]) << 8 | byte_of(part[0]);
}

class Ribbon {
public:
  Ribbon(const Trail &trail, float progress, const float (&axis)[3],
         TrailVertex *out)
      : trail_(trail), progress_(progress), axis_{axis[0], axis[1], axis[2]},
        half_width_(held(trail.half_width, progress)),
        repeats_(held(trail.repeats, progress)),
        per_length_((float)((x87_real)1.0f / trail.repeat_length)),
        near_((repeats_ < 0.0f) ? 0.0f : 1.0f), first_(out), next_(out) {}

  int draw(uint32_t colour) {
    const int count = trail_.count;
    Vec3 side = side_of(0);
    float along = length(0);
    pair(point(0), side, width_at(0), along, 0u);
    along = further(along, 1);

    for (int i = 1; i < count - 1; i++) {
      const Vec3 next_side = side_of(i);
      if (i == count - 2) {
        pair(point(i), side, width_at(i), along, colour);
        along = repeats_;
        side = next_side;
        break;
      }
      const float next_along = further(along, i + 1);
      curve(i, side, next_side, along, next_along, colour);
      along = next_along;
      side = next_side;
    }
    pair(point(count - 1), side, width_at(count - 1), along, 0u);
    return (int)(next_ - first_);
  }

private:
  int slot(int index) const {
    const int at = trail_.oldest + index;
    return at < kTrailPoints ? at : at - kTrailPoints;
  }

  Vec3 point(int index) const {
    Vec3 out;
    std::memcpy(&out, trail_.points + slot(index) * 3, sizeof out);
    return out;
  }

  float length(int index) const { return trail_.lengths[slot(index)]; }

  float further(float along, int index) const {
    return (float)((x87_real)repeats_ * length(index) * per_length_ + along);
  }

  /* The axis crossed with the segment from point `index` on. */
  Vec3 side_of(int index) const {
    const Vec3 a = point(index);
    const Vec3 b = point(index + 1);
    Vec3 to{(float)((x87_real)b.x - a.x), (float)((x87_real)b.y - a.y),
            (float)((x87_real)b.z - a.z)};
    const x87_real length2 =
        (x87_real)to.x * to.x + (x87_real)to.y * to.y + (x87_real)to.z * to.z;
    if (length2 > kShortest2) {
      const x87_real scale = (x87_real)1.0f / std::sqrt(length2);
      to = {(float)(scale * to.x), (float)(scale * to.y),
            (float)(scale * to.z)};
    }
    return {(float)((x87_real)to.z * axis_.y - (x87_real)to.y * axis_.z),
            (float)((x87_real)to.x * axis_.z - (x87_real)to.z * axis_.x),
            (float)((x87_real)to.y * axis_.x - (x87_real)to.x * axis_.y)};
  }

  x87_real width_at(int index) const {
    x87_real fade = 1.0f;
    if (!trail_.never_fades) {
      fade = (x87_real)index / (x87_real)trail_.count +
             ((x87_real)kHalf - progress_);
      fade = fade > 1.0f ? (x87_real)1.0f : fade < 0.0f ? (x87_real)0.0f : fade;
    }
    return fade * half_width_;
  }

  /* The ribbon's two edges at `centre`. */
  void pair(const Vec3 &centre, const Vec3 &side, x87_real width, float along,
            uint32_t colour) {
    const x87_real x = (x87_real)(float)(side.x * width) * kHalf;
    const x87_real y = (x87_real)(float)(side.y * width) * kHalf;
    const x87_real z = (x87_real)(float)(side.z * width) * kHalf;
    *next_++ = {
        {(float)(x + centre.x), (float)(y + centre.y), (float)(z + centre.z)},
        {along, near_},
        colour};
    *next_++ = {
        {(float)(centre.x - x), (float)(centre.y - y), (float)(centre.z - z)},
        {along, 1.0f - near_},
        colour};
  }

  /* One coordinate of the Catmull-Rom curve between p[1] and p[2]. */
  static float curved(const float (&p)[4], float s) {
    const float after3 = (float)((x87_real)p[2] * 3.0f);
    const x87_real before3 = (x87_real)p[0] * 3.0f;
    const x87_real square = before3 - (x87_real)p[1] * 6.0f + after3;
    const x87_real cube = (x87_real)p[1] * 3.0f - p[0] - after3 + p[3];
    const x87_real rising =
        ((square + cube * s) * s + ((x87_real)after3 - before3)) * s;
    const x87_real start = (x87_real)p[1] * 4.0f + p[0] + p[2];
    return (float)((rising + start) * kSixth);
  }

  /* The four pairs from point `index` up to the next. */
  void curve(int index, const Vec3 &side, const Vec3 &next_side, float along,
             float next_along, uint32_t colour) {
    const Vec3 p[4] = {point(index - 1), point(index), point(index + 1),
                       point(index + 2)};
    const float x[4] = {p[0].x, p[1].x, p[2].x, p[3].x};
    const float y[4] = {p[0].y, p[1].y, p[2].y, p[3].y};
    const float z[4] = {p[0].z, p[1].z, p[2].z, p[3].z};
    const x87_real width = width_at(index);
    for (int step = 0; step < kSteps; step++) {
      const float s = (float)step * 0.25f;
      const auto between = [s](float from, float to) {
        return (float)(((x87_real)to - from) * s + from);
      };
      const Vec3 here{between(side.x, next_side.x),
                      between(side.y, next_side.y),
                      between(side.z, next_side.z)};
      pair({curved(x, s), curved(y, s), curved(z, s)}, here, width,
           (float)(((x87_real)1.0f - s) * along + (x87_real)next_along * s),
           colour);
    }
  }

  const Trail &trail_;
  float progress_;
  Vec3 axis_;
  float half_width_, repeats_, per_length_, near_;
  TrailVertex *first_, *next_;
};

} // namespace

int trail_ribbon(const Trail &trail, x87_real progress, const float (&axis)[3],
                 TrailVertex (&out)[kTrailVertices]) {
  const float t = (float)progress;
  return Ribbon(trail, t, axis, out).draw(packed_colour(trail, progress, t));
}

} // namespace x2::native
