/* point_sprites.hpp has the contract. */
#include "point_sprites.hpp"

#include "x87_exact.h"

#include <cmath>
#include <cstring>

namespace x2::native {
namespace {

/* start + velocity t + acceleration t^2, every step a float. */
float moved(float start, float velocity, float acceleration,
            ParticleMoment at) {
  const float second = (float)((x87_real)at.t2 * acceleration);
  const float first = (float)((x87_real)at.t * velocity);
  const float straight = (float)((x87_real)first + start);
  return (float)((x87_real)second + straight);
}

uint32_t byte_of(float value) {
  return (uint32_t)(int32_t)(int64_t)((x87_real)value * 255.0f + 0.5f);
}

} // namespace

bool particle_time(const ParticleTime &clock, const Particle &particle,
                   float *time) {
  float age = particle.age;
  if (clock.own_rate) {
    age = (float)((x87_real)clock.now * particle.age_rate + particle.age);
  }
  const bool alive =
      !clock.bounded || (!(age < clock.first) && !(age > clock.last));
  if (clock.wraps && alive) {
    age = std::fmod(age, 1.0f);
  }
  *time = age;
  return alive;
}

ParticleMoment particle_moment(float time) {
  return {time, (float)((x87_real)time * time)};
}

void particle_position(const Particle &p, ParticleMoment at, float (&out)[3]) {
  for (unsigned i = 0; i < 3u; i++) {
    out[i] = moved(p.position[i], p.velocity[i], p.acceleration[i], at);
  }
}

void particle_colour(const Particle &p, ParticleMoment at, float (&out)[4]) {
  for (unsigned i = 0; i < 4u; i++) {
    out[i] =
        moved(p.colour[i], p.colour_velocity[i], p.colour_acceleration[i], at);
  }
}

float particle_size(const Particle &p, ParticleMoment at) {
  return (float)((x87_real)at.t2 * p.size_acceleration[0] +
                 (x87_real)at.t * p.size_velocity[0] + p.size[0]);
}

void particle_sizes(const Particle &p, ParticleMoment at, float (&out)[2]) {
  const float x = (float)((x87_real)at.t * p.size_velocity[0] + p.size[0]);
  const float y = (float)((x87_real)at.t * p.size_velocity[1] + p.size[1]);
  const float y2 = (float)((x87_real)at.t2 * p.size_acceleration[1]);
  out[0] = (float)((x87_real)at.t2 * p.size_acceleration[0] + x);
  out[1] = (float)((x87_real)y2 + y);
}

float particle_turn(const Particle &p, ParticleMoment at) {
  return (float)((x87_real)p.turn[0] * at.t2 + (x87_real)p.turn[1] * at.t +
                 p.turn[2]);
}

uint32_t pack_colour_abgr(const float (&colour)[4], const float *most,
                          const float *least) {
  uint32_t packed = 0;
  for (unsigned i = 4; i-- > 0;) {
    float value = colour[i];
    if (value > most[i]) {
      value = most[i];
    }
    if (value < least[i]) {
      value = least[i];
    }
    packed = (packed << 8) | byte_of(value);
  }
  return packed;
}

uint32_t vertex_colour(uint32_t abgr) {
  return (abgr & 0xff00ff00u) | ((abgr & 0xffu) << 16) | ((abgr >> 16) & 0xffu);
}

void sprite_window_centre(const float *position, const float *matrix,
                          float (&centre)[3]) {
  const x87_real x = position[0];
  const x87_real y = position[1];
  const x87_real z = position[2];
  float at[4];
  for (unsigned i = 0; i < 4u; i++) {
    at[i] = (float)(z * matrix[8u + i] + y * matrix[4u + i] + x * matrix[i] +
                    matrix[12u + i]);
  }
  const x87_real scale = (x87_real)1.0f / at[3];
  centre[0] = (float)(at[0] * scale);
  centre[1] = (float)(at[1] * scale);
  centre[2] = -at[3];
}

void sprite_corners(const float (&centre)[3], const SpriteShape &shape,
                    float (&corners)[6][3]) {
  /* In double on every host: the x87's 80-bit pair costs three times as much
     and rounds to the same corners. */
  double cosine = 1.0;
  float sine = 0.0f;
  if (shape.radian != 0.0f) {
    const double angle = shape.radian;
    cosine = std::cos(angle);
    sine = (float)std::sin(angle);
  }
  const float x = centre[0];
  const float y = centre[1];
  const float xc = (float)(shape.half[0] * cosine);
  const float yc = (float)(shape.half[1] * cosine);
  const float xs = (float)((x87_real)shape.half[0] * sine);
  const x87_real ys_wide = (x87_real)shape.half[1] * sine;
  const float ys = (float)ys_wide;
  const float across = (float)(ys_wide + xc);
  const x87_real down_wide = (x87_real)yc - xs;
  const float down = (float)down_wide;
  const float across_back = (float)((x87_real)xc - ys);
  const float down_back = (float)((x87_real)xs + yc);

  const float left[2] = {(float)((x87_real)x - across), (float)(down_wide + y)};
  const float low[2] = {(float)((x87_real)x - across_back),
                        (float)((x87_real)y - down_back)};
  const float high[2] = {(float)((x87_real)across_back + x),
                         (float)((x87_real)down_back + y)};
  const float right[2] = {(float)((x87_real)across + x),
                          (float)((x87_real)y - down)};
  const float *const order[6] = {left, low, high, right, high, low};
  for (unsigned i = 0; i < 6u; i++) {
    corners[i][0] = order[i][0];
    corners[i][1] = order[i][1];
    corners[i][2] = centre[2];
  }
}

} // namespace x2::native
