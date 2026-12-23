/*
 * trail_ribbon_override.cpp -- XMen2.exe's ribbon trail (FxTrail_Draw,
 * 0x0040c0e0) as a native override over trail_ribbon.cpp.
 *
 * The guest's body works out up to 174 vertices for every trail on every frame
 * through about ten calls each. This answers only where the two methods it asks
 * its object for, and the one that takes a vertex, are the ones the program
 * ships; starting the vertex list and drawing it stay the guest's.
 *
 * THE CONTRACT is the writer's vertices, its count and its three positions,
 * then ESP. EAX, ECX and EDX are left alone and the x87 stack is balanced, as
 * the caller needs.
 *
 * `gfx.trails=0` turns it off. `gfx.trails_verify` lets the guest's body draw
 * and aborts on any vertex the native one would have made different.
 */
#include "trail_ribbon.hpp"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_memory.h"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "x87_exact.h"
#include "xmen2_symbols.hpp"

#include <lucent/cvar_c.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;

constexpr const char *kModule = "XMen2.exe";
/* The deepest of the body and of what it calls. */
constexpr unsigned kPushes = 7u;

/* The trail, from its own start; `this` is its second base. */
constexpr std::uint32_t kSecondBase = 0x104u;
constexpr std::uint32_t kTrDuration = 0x24u, kTrStart = 0x28u,
                        kTrColours = 0x90u, kTrColourStride = 0x14u,
                        kTrFlags = 0xfcu, kTrHalfWidth = 0x10cu,
                        kTrRepeats = 0x134u, kTrCount = 0x148u,
                        kTrNewest = 0x14au, kTrRepeatLength = 0x14cu,
                        kTrPoints = 0x150u, kTrLengths = 0x270u;
constexpr std::uint32_t kNeverFades = 0x10u, kColourTimesAlpha = 0x100u,
                        kLiesAcross = 0x40000u;
/* Its methods' slots. */
constexpr std::uint32_t kProgressSlot = 0xf4u, kAxesSlot = 0xf8u;
/* The vertex writer. */
constexpr std::uint32_t kWrRoom = 0x0cu, kWrFirst = 0x14u, kWrAdded = 0x20u,
                        kWrUvSets = 0x24u, kWrPosition = 0x28u,
                        kWrColour = 0x2cu, kWrUv = 0x30u,
                        kWrPositionStride = 0x48u, kWrColourStride = 0x64u,
                        kWrUvStride = 0x80u;
constexpr std::uint32_t kBeginSlot = 0x04u, kAddSlot = 0x10u, kEndSlot = 0x14u;
constexpr std::uint32_t kTriangleStrip = 1u;

int s_enabled = -1;
int s_verify = -1;

bool enabled() {
  if (__builtin_expect(s_enabled < 0, 0)) {
    s_enabled = lucent_cvar_flag("gfx.trails", 1) ? 1 : 0;
    s_verify = x87_verify_requested("gfx.trails_verify");
  }
  return s_enabled != 0;
}

bool slot_is(std::uint32_t object, std::uint32_t slot, std::uint32_t body) {
  return RD32(RD32(object) + slot) == body;
}

std::int16_t short_at(std::uint32_t address) {
  return (std::int16_t)RD16(address);
}

float float_at(std::uint32_t address) { return (float)RDF32(address); }

TrailHeldCurve held_curve(std::uint32_t address) {
  TrailHeldCurve out;
  static_assert(sizeof out == 20u);
  std::memcpy(&out, guest_memory_as<const std::uint8_t>(address), sizeof out);
  return out;
}

/* Where the writer's next vertex goes, and how many it still takes. */
struct Room {
  std::uint32_t position, colour, uv;
  std::uint32_t position_stride, colour_stride, uv_stride;
  bool textured;
  int left;

  explicit Room(std::uint32_t writer)
      : position(RD32(writer + kWrPosition)), colour(RD32(writer + kWrColour)),
        uv(RD32(writer + kWrUv)),
        position_stride(RD32(writer + kWrPositionStride)),
        colour_stride(RD32(writer + kWrColourStride)),
        uv_stride(RD32(writer + kWrUvStride)),
        textured((std::int32_t)RD32(writer + kWrUvSets) > 0),
        left((std::int32_t)(RD32(writer + kWrRoom) - RD32(writer + kWrFirst) -
                            RD32(writer + kWrAdded)) -
             1) {}

  void step() {
    position += position_stride;
    colour += colour_stride;
    uv += textured ? uv_stride : 0u;
    left--;
  }
};

struct StoredUv {
  float uv[2];
};

StoredUv stored(const TrailVertex &vertex, bool lies_across) {
  if (lies_across) {
    return {{(float)((x87_real)1.0f - vertex.uv[1]), vertex.uv[0]}};
  }
  return {{vertex.uv[0], vertex.uv[1]}};
}

void add_vertices(std::uint32_t writer, const TrailVertex *vertices, int count,
                  bool lies_across) {
  Room room(writer);
  int added = 0;
  for (; added < count && room.left > 0; added++, room.step()) {
    const TrailVertex &vertex = vertices[added];
    std::memcpy(guest_memory_as<std::uint8_t>(room.position), vertex.position,
                sizeof vertex.position);
    if (room.textured) {
      const StoredUv uv = stored(vertex, lies_across);
      std::memcpy(guest_memory_as<std::uint8_t>(room.uv), uv.uv, sizeof uv.uv);
    }
    WR32(room.colour, vertex.colour);
  }
  WR32(writer + kWrAdded, RD32(writer + kWrAdded) + (std::uint32_t)added);
  WR32(writer + kWrPosition, room.position);
  WR32(writer + kWrColour, room.colour);
  WR32(writer + kWrUv, room.uv);
}

[[noreturn]] void differs(const char *what, int index) {
  x2_log_error("gfx.trails_verify: the native ribbon's %s of vertex %d "
               "disagrees with the guest body. trail_ribbon.cpp is wrong; not "
               "continuing.\n",
               what, index);
  std::abort();
}

/* Hold `vertices` to what the guest's body stored from `room` on. */
void require_same(Room room, const TrailVertex *vertices, int count,
                  bool lies_across) {
  static std::uint64_t checked = 0;
  for (int i = 0; i < count && room.left > 0; i++, room.step()) {
    if (std::memcmp(guest_memory_as<std::uint8_t>(room.position),
                    vertices[i].position, sizeof vertices[i].position) != 0) {
      differs("position", i);
    }
    if (RD32(room.colour) != vertices[i].colour) {
      differs("colour", i);
    }
    const StoredUv uv = stored(vertices[i], lies_across);
    if (room.textured && std::memcmp(guest_memory_as<std::uint8_t>(room.uv),
                                     uv.uv, sizeof uv.uv) != 0) {
      differs("texture coordinate", i);
    }
    checked++;
    if ((checked & (checked - 1u)) == 0u) {
      x2_log_info("gfx.trails_verify: %llu native vertices match the guest "
                  "body\n",
                  (unsigned long long)checked);
    }
  }
}

/* thiscall FxTrail_Draw(writer, float time, matrix), ret 0xc. */
bool trail_native(CPU *C) {
  if (!enabled() || !x87_guest_order_applies(&C->x87, kPushes)) {
    return false;
  }
  const std::uint32_t esp = C->reg[kX86pEsp];
  const std::uint32_t trail = C->reg[kX86pEcx] - kSecondBase;
  const std::uint32_t writer = RD32(esp + 4u);
  const std::uint32_t matrix = RD32(esp + 12u);
  const int count = short_at(trail + kTrCount);
  int oldest = short_at(trail + kTrNewest) - count + 1;
  oldest += oldest < 0 ? kTrailPoints : 0;
  if (count < 3 || count > kTrailPoints || oldest < 0 ||
      oldest >= kTrailPoints ||
      !slot_is(trail, kProgressSlot, exe::FxTimed_Progress) ||
      !slot_is(trail, kAxesSlot, exe::FxTrail_Axes) ||
      !slot_is(writer, kAddSlot, exe::VertexWriter_AddTextured)) {
    return false;
  }

  const std::uint32_t flags = RD32(trail + kTrFlags);
  Trail in{};
  for (std::uint32_t i = 0; i < 4u; i++) {
    in.colour[i] = guest_memory_as<const TrailCurve>(trail + kTrColours +
                                                     i * kTrColourStride);
  }
  in.half_width = held_curve(trail + kTrHalfWidth);
  in.repeats = held_curve(trail + kTrRepeats);
  in.repeat_length = float_at(trail + kTrRepeatLength);
  in.count = count;
  in.oldest = oldest;
  in.points = guest_memory_as<const float>(trail + kTrPoints);
  in.lengths = guest_memory_as<const float>(trail + kTrLengths);
  in.never_fades = (flags & kNeverFades) != 0u;
  in.colour_times_alpha = (flags & kColourTimesAlpha) != 0u;
  const bool lies_across = (flags & kLiesAcross) != 0u;
  const x87_real progress =
      ((x87_real)float_at(esp + 8u) - float_at(trail + kTrStart)) /
      float_at(trail + kTrDuration);
  const float axis[3] = {float_at(matrix + 0x08u), float_at(matrix + 0x18u),
                         float_at(matrix + 0x28u)};
  TrailVertex vertices[kTrailVertices];
  const int made = trail_ribbon(in, progress, axis, vertices);

  guest::GuestCall(*C).virtual_call(writer, kBeginSlot, {kTriangleStrip});
  if (s_verify) {
    const Room room(writer);
    CPU guest = *C;
    x86_guest_body(&guest, kModule, exe::FxTrail_Draw);
    require_same(room, vertices, made, lies_across);
  } else {
    add_vertices(writer, vertices, made, lies_across);
    guest::GuestCall(*C).virtual_call(writer, kEndSlot);
  }
  C->reg[kX86pEsp] = esp + 16u;
  return true;
}

void override_trail(CPU *C) {
  if (!trail_native(C)) {
    x86_guest_body(C, kModule, exe::FxTrail_Draw);
  }
}

__attribute__((constructor)) void trail_ribbon_register() {
  x86_register_override(kModule, exe::FxTrail_Draw, override_trail);
}

} // namespace
} // namespace x2::native
