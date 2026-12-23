/* A trail's ribbon on hand-worked values: a straight line along x seen from z,
   so its sides lie along y. */
#include "trail_ribbon.hpp"

#include <cmath>
#include <cstdio>

using namespace x2::native;

namespace {

int failures;

void check(bool condition, const char *what) {
  std::printf("  %s  %s\n", condition ? "pass" : "FAIL", what);
  failures += condition ? 0 : 1;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

bool is(const TrailVertex &v, float x, float y, float u, float w,
        uint32_t colour) {
  return near(v.position[0], x) && near(v.position[1], y) &&
         near(v.position[2], 5.0f) && near(v.uv[0], u) && near(v.uv[1], w) &&
         v.colour == colour;
}

} // namespace

int main() {
  /* Points 10, 11, 12, 13 along x, kept from slot 22 of the ring on. */
  float points[kTrailPoints * 3] = {};
  float lengths[kTrailPoints] = {};
  for (int i = 0; i < 4; i++) {
    const int slot = (22 + i) % kTrailPoints;
    points[slot * 3] = 10.0f + (float)i;
    points[slot * 3 + 2] = 5.0f;
    lengths[slot] = i == 0 ? 0.0f : 1.0f;
  }
  const TrailCurve red{0.0f, 0.0f, 1.0f}, green{0.0f, 2.0f, 0.0f},
      blue{-4.0f, 0.0f, 0.0f}, alpha{0.0f, 1.0f, 0.0f};
  Trail trail{};
  trail.colour[0] = &red;
  trail.colour[1] = &green;
  trail.colour[2] = &blue;
  trail.colour[3] = &alpha;
  trail.half_width = {{0.0f, 0.0f, 9.0f}, 4.0f, 1.0f};
  trail.repeats = {{0.0f, 0.0f, 2.0f}, 8.0f, -8.0f};
  trail.repeat_length = 4.0f;
  trail.count = 4;
  trail.oldest = 22;
  trail.points = points;
  trail.lengths = lengths;
  trail.never_fades = true;
  const float axis[3] = {0.0f, 0.0f, 1.0f};

  TrailVertex out[kTrailVertices];
  check(trail_ribbon(trail, 0.5f, axis, out) == 14,
        "four points make one curved segment: 2 + 8 + 2 + 2 vertices");
  const uint32_t colour = 0x7f00ffffu;
  check(is(out[0], 10.0f, 2.0f, 0.0f, 1.0f, 0u) &&
            is(out[1], 10.0f, -2.0f, 0.0f, 0.0f, 0u),
        "the first pair is clear, half the held width to either side");
  check(is(out[2], 11.0f, 2.0f, 0.5f, 1.0f, colour) &&
            is(out[6], 11.5f, 2.0f, 0.75f, 1.0f, colour) &&
            is(out[9], 11.75f, -2.0f, 0.875f, 0.0f, colour),
        "a segment is cut in four, texture and position with it");
  check(is(out[10], 12.0f, 2.0f, 1.0f, 1.0f, colour),
        "the last segment is one pair at its start");
  check(is(out[12], 13.0f, 2.0f, 2.0f, 1.0f, 0u) &&
            is(out[13], 13.0f, -2.0f, 2.0f, 0.0f, 0u),
        "the last pair is clear and its texture position is the repeats");

  trail.never_fades = false;
  trail_ribbon(trail, 0.75f, axis, out);
  check(near(out[0].position[1], 0.0f) && near(out[10].position[1], 0.5f) &&
            near(out[12].position[1], 1.0f),
        "a fading trail narrows from its oldest point");

  trail.colour_times_alpha = true;
  trail_ribbon(trail, 0.5f, axis, out);
  check(out[2].colour == 0x7f007f7fu, "its colour can carry its alpha");

  trail.repeats.curve.c = -2.0f;
  trail_ribbon(trail, 0.5f, axis, out);
  check(out[0].uv[1] == 0.0f && out[1].uv[1] == 1.0f && out[2].uv[0] == -0.5f,
        "repeats below nothing turn the texture round");
  return failures ? 1 : 0;
}
