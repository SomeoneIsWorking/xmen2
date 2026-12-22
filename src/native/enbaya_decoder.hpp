/*
 * enbaya_decoder.hpp -- libIGSg's player of the game's packed animations
 * (Enbaya), as host arithmetic in the guest's x87 order (x87_exact.h).
 *
 * An animation is a first pose and, for each of its steps, the change of
 * velocity of the tracks that change. The decoder keeps the pose of the step
 * it is on and of the one beside it; playing forward a step reads that step's
 * changes and moves every track by its velocity. Every playing animation of
 * every character steps this way, and one that starts over, or is asked for a
 * later time, runs all the steps between in one frame.
 *
 * The layouts are the guest's own bytes.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace x2::native {

struct EnbayaPose {
  float rotation[4];
  float position[3];
  float time;
};

struct EnbayaTrack {
  EnbayaPose pose[2];
  float velocity[7];
  uint8_t changes; /* a bit per element whose velocity the stream changes */
  uint8_t unused[3];
};
static_assert(sizeof(EnbayaTrack) == 0x60);
static_assert(offsetof(EnbayaTrack, changes) == 0x5c);

constexpr unsigned kEnbayaElements = 7u;

/* 0x1006dde0 for one track: `to` is `from` moved by `step` seconds of
   velocity, its rotation made unit length again. */
void enbaya_step(EnbayaTrack &track, unsigned from, unsigned to, float step,
                 float time);

} // namespace x2::native
