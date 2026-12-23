/*
 * The pixel shaders the game makes.
 *
 * All of them are ps.1.1 programs inside libIGSg.dll, four in number, and
 * nothing in the game writes another. The two that add a reflection through a
 * gloss map are known here by their tokens and lowered to the fixed combiner;
 * the two that also blend by a constant have not been seen in use, and
 * creating one is refused with its tokens in the log.
 */
#pragma once

#include <cstdint>

namespace x2::d3d8 {

enum class PixelProgram : uint32_t {
  None = 0,
  /* v0 + t0 * t1: a gloss map in stage 0, the reflection in stage 1. */
  GlossOnColour = 1,
  /* v0 * t0 + t1 * t2: a base texture, its gloss, the reflection. */
  GlossOnTexture = 2,
};

/* The handle of the program `code` holds, or 0 for one not known. */
uint32_t d3d8_ps_create(const uint32_t *code);
/* 1 when `handle` was live. */
int d3d8_ps_delete(uint32_t handle);
/* The program a live handle names; None for any other value. */
PixelProgram d3d8_ps_program(uint32_t handle);

} // namespace x2::d3d8
