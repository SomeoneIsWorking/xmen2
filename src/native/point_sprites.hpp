/*
 * point_sprites.hpp -- libIGGfx's particles as host arithmetic, in the guest's
 * x87 order and 32-bit spills (x87_exact.h): where a particle is, its colour,
 * size and turn at a time (igParticleArray::setNonConstantParticle,
 * 0x1001c9d0), and the six corners that draw it as two triangles
 * (igPointSpriteExt::drawSprites, 0x1001f030).
 *
 * Every live particle of every effect goes through both on every frame.
 *
 * The layouts are the guest's own bytes, read in place.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace x2::native {

/* A particle is a start and its first and second change with time. */
struct Particle {
  float position[3], velocity[3], acceleration[3];
  float colour[4], colour_velocity[4], colour_acceleration[4];
  float size[2], size_velocity[2], size_acceleration[2];
  float unused_6c[4];
  float turn[3]; /* with time squared, with time, constant */
  float age_rate, age;
};
static_assert(offsetof(Particle, size) == 0x54);
static_assert(offsetof(Particle, turn) == 0x7c);
static_assert(offsetof(Particle, age) == 0x8c);

/* When a particle of the array is alive, and its own time then. */
struct ParticleTime {
  float now;
  bool own_rate; /* its age counts at its own rate */
  bool bounded, wraps;
  float first, last;
};
/* igParticleArray::computeParticleLifetime (0x1001c960). */
bool particle_time(const ParticleTime &clock, const Particle &particle,
                   float *time);

struct ParticleMoment {
  float t, t2;
};
ParticleMoment particle_moment(float time);

void particle_position(const Particle &p, ParticleMoment at, float (&out)[3]);
void particle_colour(const Particle &p, ParticleMoment at, float (&out)[4]);
float particle_size(const Particle &p, ParticleMoment at);
void particle_sizes(const Particle &p, ParticleMoment at, float (&out)[2]);
float particle_turn(const Particle &p, ParticleMoment at);

/* igVec4f::packColor (0x10021840) in its format 1: red in the low byte and
   alpha in the high one, clamped between the library's `most` and `least`. */
uint32_t pack_colour_abgr(const float (&colour)[4], const float *most,
                          const float *least);
/* igDxVertexArray1_1::setColor's swap to the vertex's own order, ARGB. */
uint32_t vertex_colour(uint32_t abgr);

struct SpriteShape {
  float half[2];
  float radian;
};
/* `centre` is in view space. */
void sprite_corners(const float (&centre)[3], const SpriteShape &shape,
                    float (&corners)[6][3]);

/* A particle's centre through `matrix`, for a sprite sized in the window: the
   divided x and y, and the depth as the projection wants it. */
void sprite_window_centre(const float *position, const float *matrix,
                          float (&centre)[3]);

} // namespace x2::native
