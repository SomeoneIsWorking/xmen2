/* See d3d8_pixel_shader.h. */
#include "d3d8_pixel_shader.h"

#include "../native/x2_log.h"

#include <cstdio>
#include <cstring>

namespace x2::d3d8 {
namespace {

constexpr uint32_t kEnd = 0x0000ffffu;
constexpr uint32_t kHandle = 0x50530000u;
constexpr unsigned kLongest = 64;

/* tex t0; tex t1; mad r0.rgb, t0, t1, v0; +mov r0.a, v0 */
constexpr uint32_t kGlossOnColour[] = {
    0xffff0101u, 0x00000042u, 0xb00f0000u, 0x00000042u, 0xb00f0001u,
    0x00000004u, 0x80070000u, 0xb0e40000u, 0xb0e40001u, 0x90e40000u,
    0x40000001u, 0x80080000u, 0x90e40000u, kEnd};

/* tex t0; tex t1; tex t2; mul r1.rgb, t1, t2; mad r0.rgb, v0, t0, r1;
   +mul r0.a, v0, t0 */
constexpr uint32_t kGlossOnTexture[] = {
    0xffff0101u, 0x00000042u, 0xb00f0000u, 0x00000042u, 0xb00f0001u,
    0x00000042u, 0xb00f0002u, 0x00000005u, 0x80070001u, 0xb0e40001u,
    0xb0e40002u, 0x00000004u, 0x80070000u, 0x90e40000u, 0xb0e40000u,
    0x80e40001u, 0x40000005u, 0x80080000u, 0x90e40000u, 0xb0e40000u,
    kEnd};

/* How many live shaders hold each program, by its value. */
unsigned g_live[3];

template <size_t N>
bool is(const uint32_t *code, unsigned count, const uint32_t (&program)[N]) {
  return count == N && std::memcmp(code, program, sizeof program) == 0;
}

void report(const uint32_t *code, unsigned count) {
  char line[kLongest * 9 + 1];
  int at = 0;
  for (unsigned i = 0; i < count; i++)
    at += std::snprintf(line + at, sizeof line - (size_t)at, " %08x", code[i]);
  x2_log_error("d3d8: CreatePixelShader was given a program this host does "
               "not have, and refused it:%s\n",
               line);
}

} // namespace

uint32_t d3d8_ps_create(const uint32_t *code) {
  unsigned count = 0;
  while (count < kLongest && code[count] != kEnd)
    count++;
  if (count < kLongest)
    count++;
  const PixelProgram program =
      is(code, count, kGlossOnColour)    ? PixelProgram::GlossOnColour
      : is(code, count, kGlossOnTexture) ? PixelProgram::GlossOnTexture
                                         : PixelProgram::None;
  if (program == PixelProgram::None) {
    report(code, count);
    return 0;
  }
  g_live[(uint32_t)program]++;
  return kHandle | (uint32_t)program;
}

int d3d8_ps_delete(uint32_t handle) {
  const PixelProgram program = d3d8_ps_program(handle);
  if (program == PixelProgram::None)
    return 0;
  g_live[(uint32_t)program]--;
  return 1;
}

PixelProgram d3d8_ps_program(uint32_t handle) {
  const uint32_t program = handle & 0xffffu;
  if ((handle & 0xffff0000u) != kHandle || !program || program > 2u ||
      !g_live[program])
    return PixelProgram::None;
  return (PixelProgram)program;
}

} // namespace x2::d3d8
