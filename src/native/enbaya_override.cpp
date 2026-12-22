/*
 * enbaya_override.cpp -- libIGSg.dll's animation decoder as native overrides
 * over enbaya_decoder.cpp: the step of every track (0x1006dde0) and the
 * question for the two poses around a time (0x1006e300), which is also
 * completed in place as a JIT leaf while the decoder already stands there.
 * Moving the decoder to another time (0x1006dff0), and reading the stream of
 * changes, stay the guest's.
 *
 * THE CONTRACT is the decoder's bytes, the two pointers and ESP; both are the
 * decoder's own functions, and no caller reads a register after them.
 *
 * Each answers where x87_guest_order_applies() (x87_exact.h).
 * `animation.decoder=0` turns them off; `animation.decoder_verify` runs the
 * guest's body after every answer and needs an exact host.
 */
#include "enbaya_decoder.hpp"
#include "x87_exact.h"

#include "guest_body.h"
#include "guest_memory.h"
#include "libigsg_symbols.hpp"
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

namespace igsg = x2::symbols::libigsg;
constexpr const char *kModule = "libIGSg.dll";
/* The deepest either body pushes the x87 stack. */
constexpr unsigned kPushes = 6u;

struct EnbayaDecoder {
  uint32_t step;
  float later;   /* the time of the pose the decoder is on */
  float earlier; /* and of the one before it */
  uint32_t animation;
  uint32_t tracks; /* when they are on the heap */
  uint8_t unused_14[0xa9 - 0x14];
  uint8_t current; /* which pose of each track is the later one */
  uint8_t unused_aa;
  uint8_t on_heap;
  uint8_t unused_ac[4];
  uint8_t own_tracks[4];
};
static_assert(offsetof(EnbayaDecoder, current) == 0xa9);
static_assert(offsetof(EnbayaDecoder, on_heap) == 0xab);
static_assert(offsetof(EnbayaDecoder, own_tracks) == 0xb0);

/* -1 until first use, then the cvars' answers. */
int s_enabled = -1;
int s_verify = -1;

bool enabled() {
  if (__builtin_expect(s_enabled < 0, 0)) {
    s_enabled = lucent_cvar_flag("animation.decoder", 1) ? 1 : 0;
    s_verify = x87_verify_requested("animation.decoder_verify");
  }
  return s_enabled != 0;
}

bool answers(const CPU *C) {
  return enabled() && x87_guest_order_applies(&C->x87, kPushes) != 0;
}

void require(bool same, const char *what) {
  static uint64_t checked = 0;
  if (!same) {
    x2_log_error("animation.decoder_verify: the native %s disagrees with the "
                 "guest body. enbaya_decoder.cpp is wrong; not continuing.\n",
                 what);
    std::abort();
  }
  checked++;
  if ((checked & (checked - 1u)) == 0u) {
    x2_log_info("animation.decoder_verify: %llu native answers match the "
                "guest body\n",
                (unsigned long long)checked);
  }
}

/* The guest's step from the bytes the native one started from. */
void verify_step(const CPU *C, uint32_t tracks,
                 const std::vector<EnbayaTrack> &before) {
  const uint32_t bytes = (uint32_t)(before.size() * sizeof(EnbayaTrack));
  std::vector<EnbayaTrack> native(before.size());
  guest_memory_read(tracks, native.data(), bytes);
  guest_memory_write(tracks, before.data(), bytes);
  EnbayaDecoder &decoder = *guest_memory_as<EnbayaDecoder>(C->reg[kX86pEcx]);
  const uint8_t current = decoder.current;
  decoder.current ^= 1u;
  CPU guest = *C;
  x86_guest_body(&guest, kModule, igsg::Enbaya_Step);
  std::vector<EnbayaTrack> theirs(before.size());
  guest_memory_read(tracks, theirs.data(), bytes);
  require(guest.reg[kX86pEsp] == C->reg[kX86pEsp] + 20u &&
              decoder.current == current &&
              std::memcmp(native.data(), theirs.data(), bytes) == 0,
          "step");
}

/* thiscall step(tracks, seconds, time, forward), ret 16. */
int step_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const int32_t count = (int32_t)RD32(esp + 4u);
  EnbayaDecoder &decoder = *guest_memory_as<EnbayaDecoder>(C->reg[kX86pEcx]);
  if (!answers(C) || count < 0 || decoder.current > 1u) {
    return 0;
  }
  const float seconds = (float)RDF32(esp + 8u);
  const float time = (float)RDF32(esp + 12u);
  const bool forward = (RD32(esp + 16u) & 0xffu) != 0u;
  EnbayaTrack *tracks = guest_memory_as<EnbayaTrack>(decoder.tracks);
  static std::vector<EnbayaTrack> before;
  if (s_verify) {
    before.assign(tracks, tracks + count);
  }
  decoder.current ^= 1u;
  const unsigned to = forward ? decoder.current : decoder.current ^ 1u;
  for (int32_t i = 0; i < count; i++) {
    enbaya_step(tracks[i], to ^ 1u, to, seconds, time);
  }
  if (s_verify && count > 0) {
    verify_step(C, decoder.tracks, before);
  }
  C->reg[kX86pEsp] = esp + 20u;
  return 1;
}

/* thiscall poses(track, time, &earlier, &later), ret 16: declined where the
   decoder has to move first. */
int poses_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t self = C->reg[kX86pEcx];
  const float time = (float)RDF32(esp + 8u);
  const EnbayaDecoder &decoder = *guest_memory_as<const EnbayaDecoder>(self);
  if (!answers(C) || !(time <= decoder.later && time >= decoder.earlier)) {
    return 0;
  }
  const uint32_t track =
      (decoder.on_heap ? decoder.tracks
                       : self + (uint32_t)offsetof(EnbayaDecoder, own_tracks)) +
      RD32(esp + 4u) * (uint32_t)sizeof(EnbayaTrack);
  const uint32_t later = track + decoder.current * (uint32_t)sizeof(EnbayaPose);
  const uint32_t earlier =
      track + (decoder.current ^ 1u) * (uint32_t)sizeof(EnbayaPose);
  const uint32_t earlier_at = RD32(esp + 12u);
  const uint32_t later_at = RD32(esp + 16u);
  if (s_verify) {
    CPU guest = *C;
    x86_guest_body(&guest, kModule, igsg::Enbaya_Poses);
    require(guest.reg[kX86pEsp] == esp + 20u && RD32(later_at) == later &&
                RD32(earlier_at) == earlier,
            "pose question");
  }
  WR32(later_at, later);
  WR32(earlier_at, earlier);
  C->reg[kX86pEsp] = esp + 20u;
  return 1;
}

void override_step(CPU *C) {
  if (!step_native(C)) {
    x86_guest_body(C, kModule, igsg::Enbaya_Step);
  }
}
void override_poses(CPU *C) {
  if (!poses_native(C)) {
    x86_guest_body(C, kModule, igsg::Enbaya_Poses);
  }
}
int leaf_step(CPU *C) { return enabled() && !s_verify && step_native(C); }
int leaf_poses(CPU *C) { return enabled() && !s_verify && poses_native(C); }

__attribute__((constructor)) void enbaya_register_overrides() {
  x86_register_override(kModule, igsg::Enbaya_Step, override_step);
  x86_register_override_leaf(kModule, igsg::Enbaya_Step, leaf_step);
  x86_register_override(kModule, igsg::Enbaya_Poses, override_poses);
  x86_register_override_leaf(kModule, igsg::Enbaya_Poses, leaf_poses);
}

} // namespace
} // namespace x2::native
