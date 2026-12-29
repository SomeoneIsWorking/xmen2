/*
 * The game's fade-out before it stops every sound, without the wait.
 *
 * FUN_0058fc70(seconds) on the sound manager lowers the volumes in steps and
 * stops all sounds. After every step it stands in FUN_0058fdf0, which ticks
 * the manager over and over for 0.16 s (0x0069d260). The picture froze that
 * long, twice, whenever Options opened, and at other menus, movies and level
 * changes. The mixer plays the falling sound on its own here, so the game
 * stops its sounds at once and goes on.
 */
#include "dsound_mixer.h"
#include "guest_body.h"
#include "guest_call.hpp"
#include "x86rt.h"
#include "x86rt_native.h"

namespace x2::native {
namespace {

constexpr std::uint32_t kFadeOut = 0x0058fc70u;
constexpr std::uint32_t kSettle = 0x0058fdf0u;
/* The manager's fields, and its tick's place in its vtable. */
constexpr std::uint32_t kLive = 0x4u;
constexpr std::uint32_t kReady = 0xd0afu;
constexpr std::uint32_t kOff = 0xd0aeu;
constexpr std::uint32_t kTick = 0x2cu;
/* A music stream is written 32 KB ahead of what is heard, 0.18 s at 44.1 kHz,
   so this much can be mixed ahead. */
constexpr double kFadeSeconds = 0.16;

/* __thiscall void(float seconds) */
void override_0058fc70(CPU *C) {
  const std::uint32_t self = C->reg[kX86pEcx];
  const bool plays = RD8(self + kReady) != 0u && RD8(self + kOff) == 0u;
  if (plays) {
    dsound_mixer_fade_out(kFadeSeconds);
    /* The game's own steps are the fade that was just mixed. */
    WR32(C->reg[kX86pEsp] + 4u, 0u);
  }
  x86_guest_body(C, "XMen2.exe", kFadeOut);
  if (plays) {
    dsound_mixer_fade_done();
  }
}

/* __thiscall void(): one tick in place of 0.16 s of them. */
void override_0058fdf0(CPU *C) {
  const std::uint32_t self = C->reg[kX86pEcx];
  if (RD8(self + kLive) != 0u) {
    x2::guest::GuestCall(*C).virtual_call(self, kTick);
  }
  C->reg[kX86pEsp] += 4u;
}

__attribute__((constructor)) void register_sound_fade() {
  x86_register_override("XMen2.exe", kFadeOut, override_0058fc70);
  x86_register_override("XMen2.exe", kSettle, override_0058fdf0);
}

} // namespace
} // namespace x2::native
