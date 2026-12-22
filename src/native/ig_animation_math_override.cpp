/*
 * ig_animation_math_override.cpp -- libIGMath.dll's quaternion blend, rotation
 * matrix and point transforms as native overrides over ig_animation_math.cpp,
 * each also completed in place as a JIT leaf.
 *
 * THE CONTRACT is the floats stored, ESP and an x87 stack left as it was.
 * They are exported void functions, so EAX, ECX, EDX and the condition codes
 * are the ABI's scratch.
 *
 * Each answers where x87_guest_order_applies() (x87_exact.h) and its operands
 * are apart or the same, and leaves the other overlaps to the guest.
 * `math.animation=0` turns them off; `math.animation_verify` runs the guest's
 * body after every answer and needs an exact host.
 */
#include "ig_animation_math.hpp"
#include "x87_exact.h"

#include "guest_body.h"
#include "guest_memory.h"
#include "libigmath_symbols.hpp"
#include "override_leaf.h"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <lucent/cvar_c.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace x2::native {
namespace {

namespace igmath = x2::symbols::libigmath;
constexpr const char *kModule = "libIGMath.dll";
constexpr uint32_t kPointBytes = 12u;
constexpr uint32_t kQuaternionBytes = 16u;
constexpr uint32_t kMatrixBytes = 64u;

/* -1 until first use, then the cvars' answers. */
int s_enabled = -1;
int s_verify = -1;

bool enabled() {
  if (__builtin_expect(s_enabled < 0, 0)) {
    s_enabled = lucent_cvar_flag("math.animation", 1) ? 1 : 0;
    s_verify = x87_verify_requested("math.animation_verify");
  }
  return s_enabled != 0;
}

bool answers(const CPU *C, unsigned pushes) {
  return enabled() && x87_guest_order_applies(&C->x87, pushes) != 0;
}

bool apart(uint32_t a, uint32_t a_bytes, uint32_t b, uint32_t b_bytes) {
  return a + a_bytes <= b || b + b_bytes <= a;
}

/* Under verify: the guest's body from the same start, its output against
   `native`, `bytes` at `out`. */
void verify(const CPU *C, uint32_t ep, uint32_t out, const void *native,
            uint32_t bytes, uint32_t esp) {
  static uint64_t checked = 0;
  static std::vector<unsigned char> theirs;
  CPU guest = *C;
  x86_guest_body(&guest, kModule, ep);
  theirs.resize(bytes);
  guest_memory_read(out, theirs.data(), bytes);
  if (guest.reg[kX86pEsp] != esp || guest.x87.top != C->x87.top ||
      std::memcmp(theirs.data(), native, bytes) != 0) {
    x2_log_error("math.animation_verify: the native %s!0x%08x disagrees with "
                 "the guest body (esp %08x/%08x). ig_animation_math.cpp is "
                 "wrong; not continuing.\n",
                 kModule, ep, esp, guest.reg[kX86pEsp]);
    std::abort();
  }
  checked++;
  if ((checked & (checked - 1u)) == 0u) {
    x2_log_info("math.animation_verify: %llu native answers match the guest "
                "body\n",
                (unsigned long long)checked);
  }
}

/* thiscall slerp(t, from, to), ret 12. */
int slerp_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t self = C->reg[kX86pEcx];
  const float t = (float)RDF32(esp + 4u);
  const uint32_t from = RD32(esp + 8u);
  const uint32_t to = RD32(esp + 12u);
  if (!answers(C, 8u) || (self != from && !apart(self, kQuaternionBytes, from,
                                                 kQuaternionBytes))) {
    return 0;
  }
  const float *a = guest_memory_as<const float>(from);
  const float *b = guest_memory_as<const float>(to);
  float out[4];
  ig_quaternion_slerp(out, t, a, b);
  if (s_verify) {
    verify(C, igmath::igQuaternionf_slerp, self, out, sizeof out, esp + 16u);
  }
  guest_memory_write(self, out, sizeof out);
  C->reg[kX86pEsp] = esp + 16u;
  return 1;
}

/* thiscall getRotationMatrix(out), ret 4. */
int rotation_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t self = C->reg[kX86pEcx];
  const uint32_t out = RD32(esp + 4u);
  if (!answers(C, 5u) || !apart(self, kQuaternionBytes, out, kMatrixBytes)) {
    return 0;
  }
  const float *quaternion = guest_memory_as<const float>(self);
  float *matrix = guest_memory_as<float>(out);
  ig_quaternion_matrix(matrix, quaternion);
  if (s_verify) {
    float native[16];
    std::memcpy(native, matrix, sizeof native);
    verify(C, igmath::igQuaternionf_getRotationMatrix, out, native,
           sizeof native, esp + 8u);
  }
  C->reg[kX86pEsp] = esp + 8u;
  return 1;
}

/* thiscall transformPoint(point, matrix), ret 8: `this` is the answer. */
int point_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t self = C->reg[kX86pEcx];
  const uint32_t point = RD32(esp + 4u);
  const uint32_t matrix = RD32(esp + 8u);
  if (!answers(C, 5u) || !apart(self, kPointBytes, matrix, kMatrixBytes)) {
    return 0;
  }
  float out[3];
  ig_transform_point(out, guest_memory_as<const float>(point),
                     guest_memory_as<const float>(matrix));
  if (s_verify) {
    verify(C, igmath::igVec3f_transformPoint, self, out, sizeof out, esp + 12u);
  }
  guest_memory_write(self, out, sizeof out);
  C->reg[kX86pEsp] = esp + 12u;
  return 1;
}

/* thiscall transformPoints(points, out, count) on the matrix, ret 12. */
int points_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t self = C->reg[kX86pEcx];
  const uint32_t points = RD32(esp + 4u);
  const uint32_t out = RD32(esp + 8u);
  const uint32_t count = RD32(esp + 12u);
  const uint32_t bytes = count * kPointBytes;
  if (!answers(C, 5u) || count > 0x10000u ||
      !apart(out, bytes, self, kMatrixBytes) ||
      (points != out && !apart(points, bytes, out, bytes))) {
    return 0;
  }
  if (count != 0u) {
    const float *in = guest_memory_as<const float>(points);
    const float *matrix = guest_memory_as<const float>(self);
    if (s_verify) {
      static std::vector<float> native;
      native.resize((size_t)count * 3u);
      ig_transform_points(native.data(), in, count, matrix);
      verify(C, igmath::igMatrix44f_transformPoints, out, native.data(), bytes,
             esp + 16u);
    } else {
      ig_transform_points(guest_memory_as<float>(out), in, count, matrix);
    }
  }
  C->reg[kX86pEsp] = esp + 16u;
  return 1;
}

/* An override runs its native half and the guest body where that declines;
   the leaf is the native half alone, declined while verify runs the body. */
template <int (*Native)(CPU *), uint32_t kEntry> void override_of(CPU *C) {
  if (!Native(C)) {
    x86_guest_body(C, kModule, kEntry);
  }
}
template <int (*Native)(CPU *)> int leaf_of(CPU *C) {
  return enabled() && !s_verify && Native(C);
}
template <int (*Native)(CPU *), uint32_t kEntry> void install() {
  x86_register_override(kModule, kEntry, override_of<Native, kEntry>);
  x86_register_override_leaf(kModule, kEntry, leaf_of<Native>);
}

__attribute__((constructor)) void ig_animation_math_register_overrides() {
  install<slerp_native, igmath::igQuaternionf_slerp>();
  install<rotation_native, igmath::igQuaternionf_getRotationMatrix>();
  install<point_native, igmath::igVec3f_transformPoint>();
  install<points_native, igmath::igMatrix44f_transformPoints>();
}

} // namespace
} // namespace x2::native
