/* A particle at a time and the corners that draw it, on hand-worked values. */
#include "point_sprites.hpp"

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

} // namespace

int main() {
  Particle p{};
  p.position[0] = 1.0f;
  p.velocity[0] = 2.0f;
  p.acceleration[0] = 3.0f;
  p.colour[2] = 0.5f;
  p.colour_velocity[2] = 0.25f;
  p.size[0] = 4.0f;
  p.size[1] = 6.0f;
  p.size_velocity[1] = 1.0f;
  p.turn[0] = 0.5f;
  p.turn[1] = 0.25f;
  p.turn[2] = 1.0f;
  p.age = 0.5f;
  p.age_rate = 2.0f;

  const ParticleMoment two = particle_moment(2.0f);
  float at[3];
  particle_position(p, two, at);
  check(at[0] == 17.0f && at[1] == 0.0f, "1 + 2t + 3t^2 at 2 is 17");
  float colour[4];
  particle_colour(p, two, colour);
  check(colour[2] == 1.0f && colour[3] == 0.0f, "a colour moves with time");
  float sizes[2];
  particle_sizes(p, two, sizes);
  check(particle_size(p, two) == 4.0f && sizes[0] == 4.0f && sizes[1] == 8.0f,
        "width and height change on their own");
  check(particle_turn(p, two) == 3.5f, "the turn has its squared term first");

  float time = 0.0f;
  check(particle_time({3.0f, false, false, false, 0.0f, 0.0f}, p, &time) &&
            time == 0.5f,
        "without its own rate a particle's time is its age");
  check(particle_time({3.0f, true, false, false, 0.0f, 0.0f}, p, &time) &&
            time == 6.5f,
        "with one the clock runs at that rate from its age");
  check(!particle_time({3.0f, true, true, false, 0.0f, 6.0f}, p, &time),
        "past the last time it is not alive");
  check(particle_time({3.0f, true, true, true, 0.0f, 7.0f}, p, &time) &&
            time == 0.5f,
        "a wrapping array starts its life over");

  const float most[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  const float least[4] = {};
  const float bright[4] = {2.0f, 0.5f, -1.0f, 1.0f};
  check(pack_colour_abgr(bright, most, least) == 0xff0080ffu,
        "colours are clamped, then packed with alpha highest");
  check(vertex_colour(0xff0080ffu) == 0xffff8000u,
        "a vertex keeps red above blue");

  const float centre[3] = {10.0f, 20.0f, -5.0f};
  float corners[6][3];
  sprite_corners(centre, {{2.0f, 1.0f}, 0.0f}, corners);
  check(corners[0][0] == 8.0f && corners[0][1] == 21.0f &&
            corners[1][0] == 8.0f && corners[1][1] == 19.0f &&
            corners[2][0] == 12.0f && corners[2][1] == 21.0f &&
            corners[3][0] == 12.0f && corners[3][1] == 19.0f &&
            corners[4][0] == corners[2][0] && corners[5][0] == corners[1][0] &&
            corners[3][2] == -5.0f,
        "an upright sprite is two triangles over its box");
  sprite_corners(centre, {{2.0f, 1.0f}, 1.57079633f}, corners);
  check(near(corners[0][0], 9.0f) && near(corners[0][1], 18.0f) &&
            near(corners[3][0], 11.0f) && near(corners[3][1], 22.0f),
        "a quarter turn swaps the box's sides");

  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0};
  float window[3];
  const float far_point[3] = {4.0f, 6.0f, 2.0f};
  sprite_window_centre(far_point, identity, window);
  check(window[0] == 2.0f && window[1] == 3.0f && window[2] == -2.0f,
        "a sprite sized in the window has its centre divided by the depth");

  std::printf("%s: %d failure(s)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
