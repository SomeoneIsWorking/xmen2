/*
 * point_sprites_override.cpp -- libIGGfx.dll's igParticleArray::
 * setNonConstantParticle (0x1001c9d0) and igPointSpriteExt::drawSprites
 * (0x1001f030) as native overrides over point_sprites.cpp.
 *
 * The guest's bodies reach a vertex array through its virtual setters, about
 * forty calls for every particle on every frame. These answer only where each
 * of those setters is the one the library ships, and write what it would.
 *
 * THE CONTRACT is the bytes written: the particles' positions, colours, sizes
 * and turns in the arrays the sprite draws from, the count of live ones, the
 * triangles' corners and the array's changed flag; then ESP. EAX, ECX and EDX
 * are left alone and the x87 stack is balanced, as the callers need.
 *
 * `gfx.particles=0` turns both off. `gfx.particles_verify` runs the guest's
 * body after each native answer and aborts on any byte that differs.
 */
#include "point_sprites.hpp"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_memory.h"
#include "ig_animation_math.hpp"
#include "libiggfx_symbols.hpp"
#include "libigmath_symbols.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "x87_exact.h"

#include <lucent/cvar_c.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace x2::native {
namespace {

namespace iggfx = x2::symbols::libiggfx;
namespace igmath = x2::symbols::libigmath;

constexpr const char *kModule = "libIGGfx.dll";
constexpr std::uint32_t kLinkedBase = 0x10000000u;
/* The deepest of the two bodies and of what they call. */
constexpr unsigned kPushes = 7u;
constexpr std::uint32_t kCorners = 6u;

/* igParticleArray */
constexpr std::uint32_t kArFormat = 0x08u, kArFirstTime = 0x14u,
                        kArLastTime = 0x18u, kArTime = 0x1cu, kArStride = 0x20u,
                        kArParticles = 0x24u, kArVertices = 0x28u,
                        kArSprite = 0x30u, kArFirst = 0x34u, kArCount = 0x38u,
                        kArFlags = 0x50u, kArLive = 0x58u;
/* Its format: how much each part of a particle changes, against the limit
   the caller gives. */
constexpr std::uint32_t kFmColour = 0x0cu, kFmSize = 0x10u, kFmSizes = 0x14u,
                        kFmSizeSpace = 0x24u, kFmTurn = 0x28u,
                        kFmOwnRate = 0x2cu;
/* igPointSpriteExt */
constexpr std::uint32_t kSpContext = 0x14u, kSpVertices = 0x18u,
                        kSpSize = 0x1cu, kSpSizeSpace = 0x24u,
                        kSpMatrix = 0xe8u;
/* igVertexArray and igDxVertexArray1_1 */
constexpr std::uint32_t kVaData = 0x08u, kVaParts = 0x14u, kVaFormat = 0x1cu,
                        kVaStride = 0x38u, kVaPositionAt = 0x39u,
                        kVaColourAt = 0x3bu, kVaBlended = 0x4cu,
                        kVaStreamed = 0x4fu, kVaChanged = 0x60u;
constexpr std::uint32_t kDaSizes = 0x3cu, kDaPositions = 0x40u,
                        kDaTurns = 0x4cu, kDaVertices = 0x50u;
constexpr std::uint8_t kPartPointSize = 0x10u;
/* igVisualContext::drawPrimitives's slot; 3 is a triangle list. */
constexpr std::uint32_t kDrawSlot = 0x11cu, kTriangles = 3u;

int s_enabled = -1;
int s_verify = -1;
std::uint32_t s_shift;
const float *s_most;
const float *s_least;

bool enabled() {
  if (__builtin_expect(s_enabled < 0, 0)) {
    s_enabled = lucent_cvar_flag("gfx.particles", 1) ? 1 : 0;
    s_verify = x87_verify_requested("gfx.particles_verify");
    const std::uint32_t math = x86_module_base("libIGMath.dll") - kLinkedBase;
    s_shift = x86_module_base(kModule) - kLinkedBase;
    s_most = guest_memory_as<const float>(igmath::igVec4f_OneVector + math);
    s_least = guest_memory_as<const float>(igmath::igVec4f_ZeroVector + math);
  }
  return s_enabled != 0;
}

bool slot_is(std::uint32_t object, std::uint32_t slot, std::uint32_t linked) {
  return RD32(RD32(object) + slot) == linked + s_shift;
}

/* A vertex array the hardware's own point sprites draw from holds one vertex a
   particle, and the sprite's setters then go elsewhere. */
bool ships_vertex_setters(std::uint32_t va) {
  return (RD8(va + kVaParts) & kPartPointSize) == 0u &&
         slot_is(va, 0x5cu, iggfx::igVertexArray_getFormat) &&
         slot_is(va, 0x6cu, iggfx::igDxVertexArray1_1_setPosition) &&
         slot_is(va, 0xa0u, iggfx::igDxVertexArray1_1_setColor) &&
         slot_is(va, 0xccu, iggfx::igVertexArray_setSizes) &&
         slot_is(va, 0xd0u, iggfx::igDxVertexArray1_1_setSize) &&
         slot_is(va, 0xdcu, iggfx::igVertexArray_setRadian) &&
         slot_is(va, 0xe0u, iggfx::igVertexArray_getRadian);
}

bool ships_sprite_setters(std::uint32_t sprite) {
  return slot_is(sprite, 0x80u, iggfx::igPointSprite_setSizeSpace) &&
         slot_is(sprite, 0x88u, iggfx::igDxPointSpriteExt_setPosition) &&
         slot_is(sprite, 0x8cu, iggfx::igDxPointSpriteExt_getPosition) &&
         slot_is(sprite, 0x94u, iggfx::igDxPointSpriteExt_setColor) &&
         slot_is(sprite, 0xacu, iggfx::igPointSpriteExt_setRadian) &&
         slot_is(sprite, 0xb0u, iggfx::igPointSpriteExt_getRadian);
}

/* A vertex array's storage. `positions`, `sizes` and `turns` hold one entry a
   particle; the vertices are six a particle. */
struct Storage {
  std::uint32_t va;
  float *positions, *sizes, *turns;
  std::uint8_t *vertices;
  std::uint32_t stride;

  explicit Storage(std::uint32_t array) : va(array) {
    const std::uint32_t data = RD32(va + kVaData);
    positions = floats(data + kDaPositions);
    sizes = floats(data + kDaSizes);
    turns = floats(data + kDaTurns);
    const std::uint32_t at = RD32(data + kDaVertices);
    vertices = at ? guest_memory_as<std::uint8_t>(at) : nullptr;
    stride = RD8(va + kVaStride);
  }

  /* Whether the first `sprites` of every array are guest memory. */
  bool holds(std::uint64_t sprites) const {
    const auto fits = [sprites](const void *at, std::uint64_t each) {
      return !at || guest_memory_address(at) + sprites * each <=
                        (std::uint64_t{1} << 32);
    };
    return fits(positions, 12u) && fits(sizes, 8u) && fits(turns, 4u) &&
           fits(vertices, (std::uint64_t)kCorners * stride);
  }

  void changed() const { WR8(va + kVaChanged, RD8(va + kVaChanged) | 1u); }

private:
  static float *floats(std::uint32_t field) {
    const std::uint32_t at = RD32(field);
    return at ? guest_memory_as<float>(at) : nullptr;
  }
};

/* Bytes the native answer wrote, held while the guest's body writes them. */
class Written {
public:
  void add(const void *at, std::size_t bytes) {
    if (at && bytes) {
      const auto *from = static_cast<const std::uint8_t *>(at);
      parts_.push_back({from, {from, from + bytes}});
    }
  }
  void require_same(const char *what) const {
    static std::uint64_t checked = 0;
    for (const Part &part : parts_) {
      for (std::size_t i = 0; i < part.bytes.size(); i++) {
        if (part.at[i] != part.bytes[i]) {
          x2_log_error("gfx.particles_verify: the native %s disagrees with the "
                       "guest body at byte %zu of %zu of part %zu. "
                       "point_sprites.cpp is wrong; not continuing.\n",
                       what, i, part.bytes.size(),
                       (std::size_t)(&part - parts_.data()));
          std::abort();
        }
      }
    }
    checked++;
    if ((checked & (checked - 1u)) == 0u) {
      x2_log_info("gfx.particles_verify: %llu native answers match the guest "
                  "body\n",
                  (unsigned long long)checked);
    }
  }

private:
  struct Part {
    const std::uint8_t *at;
    std::vector<std::uint8_t> bytes;
  };
  std::vector<Part> parts_;
};

/* What of a particle the caller asks to be brought up to date. */
struct Asked {
  bool colour, size, sizes, turn;
};

Asked asked_for(std::uint32_t format, std::int32_t limit) {
  const auto above = [&](std::uint32_t field) {
    return (std::int32_t)RD32(format + field) > limit;
  };
  const bool one_size = RD32(format + kFmSizes) == 0u;
  return {above(kFmColour), one_size && above(kFmSize),
          !one_size && above(kFmSizes), above(kFmTurn)};
}

void write_particle(const Storage &to, const Asked &asked, const Particle &p,
                    ParticleMoment at, std::uint32_t index) {
  float position[3];
  particle_position(p, at, position);
  std::memcpy(to.positions + (std::size_t)index * 3u, position,
              sizeof position);
  if (asked.colour) {
    float colour[4];
    particle_colour(p, at, colour);
    const std::uint32_t packed =
        vertex_colour(pack_colour_abgr(colour, s_most, s_least));
    std::uint8_t *vertex = to.vertices +
                           (std::size_t)index * kCorners * to.stride +
                           RD8(to.va + kVaColourAt);
    for (std::uint32_t i = 0; i < kCorners; i++, vertex += to.stride) {
      std::memcpy(vertex, &packed, sizeof packed);
    }
  }
  if (asked.size) {
    to.sizes[index] = (float)((x87_real)particle_size(p, at) * 0.5f);
  }
  if (asked.sizes) {
    float sizes[2];
    particle_sizes(p, at, sizes);
    to.sizes[(std::size_t)index * 2u] = (float)((x87_real)sizes[0] * 0.5f);
    to.sizes[(std::size_t)index * 2u + 1u] = (float)((x87_real)sizes[1] * 0.5f);
  }
  if (asked.turn) {
    to.turns[index] = particle_turn(p, at);
  }
}

/* thiscall setNonConstantParticle(bool each_at_its_own_time, int limit),
   ret 8. */
bool particles_native(CPU *C) {
  if (!enabled() || !x87_guest_order_applies(&C->x87, kPushes)) {
    return false;
  }
  const std::uint32_t esp = C->reg[kX86pEsp];
  const std::uint32_t self = C->reg[kX86pEcx];
  const std::uint32_t sprite = RD32(self + kArSprite);
  const std::uint32_t va = RD32(self + kArVertices);
  /* The body lends the sprite the vertex array and takes it back; one it
     already holds would be let go. */
  if (!sprite || !va || RD32(sprite + kSpVertices) != 0u ||
      !ships_sprite_setters(sprite) || !ships_vertex_setters(va)) {
    return false;
  }
  const std::uint32_t format = RD32(self + kArFormat);
  const Asked asked = asked_for(format, (std::int32_t)RD32(esp + 8u));
  const Storage to(va);
  if (!to.positions || (asked.colour && !to.vertices) ||
      ((asked.size || asked.sizes) && !to.sizes) || (asked.turn && !to.turns)) {
    return false;
  }

  const bool own_time = RD8(esp + 4u) != 0u;
  const std::uint8_t flags = RD8(self + kArFlags);
  const float now = (float)RDF32(self + kArTime);
  const ParticleTime clock{now,
                           (std::int32_t)RD32(format + kFmOwnRate) > 1,
                           (flags & 2u) != 0u,
                           (flags & 1u) != 0u,
                           (float)RDF32(self + kArFirstTime),
                           (float)RDF32(self + kArLastTime)};
  const std::uint32_t first = RD32(self + kArFirst);
  const std::uint32_t end = first + RD32(self + kArCount);
  const std::uint32_t stride = RD32(self + kArStride);
  std::uint32_t at = RD32(self + kArParticles) + first * stride;
  ParticleMoment moment = particle_moment(now);
  std::uint32_t live = 0;
  for (std::uint32_t i = first; i < end; i++, at += stride) {
    const Particle &particle = *guest_memory_as<const Particle>(at);
    if (own_time) {
      float time = 0.0f;
      if (!particle_time(clock, particle, &time)) {
        continue;
      }
      moment = particle_moment(time);
    }
    write_particle(to, asked, particle, moment, live);
    live++;
  }
  if (live && asked.colour) {
    to.changed();
  }
  WR32(sprite + kSpSizeSpace, RD32(format + kFmSizeSpace));
  WR32(self + kArLive, live);

  if (s_verify) {
    Written written;
    written.add(to.positions, (std::size_t)live * 12u);
    written.add(asked.colour ? to.vertices : nullptr,
                (std::size_t)live * kCorners * to.stride);
    written.add(asked.size || asked.sizes ? to.sizes : nullptr,
                (std::size_t)live * (asked.sizes ? 8u : 4u));
    written.add(asked.turn ? to.turns : nullptr, (std::size_t)live * 4u);
    written.add(guest_memory_as<std::uint8_t>(self + kArLive), 4u);
    written.add(guest_memory_as<std::uint8_t>(sprite + kSpSizeSpace), 4u);
    CPU guest = *C;
    x86_guest_body(&guest, kModule,
                   iggfx::igParticleArray_setNonConstantParticle);
    written.require_same("particles");
  }
  C->reg[kX86pEsp] = esp + 12u;
  return true;
}

void override_particles(CPU *C) {
  if (!particles_native(C)) {
    x86_guest_body(C, kModule, iggfx::igParticleArray_setNonConstantParticle);
  }
}

/* thiscall drawSprites(int count, int first), ret 8. */
bool sprites_native(CPU *C) {
  if (!enabled() || !x87_guest_order_applies(&C->x87, kPushes)) {
    return false;
  }
  const std::uint32_t esp = C->reg[kX86pEsp];
  const std::uint32_t self = C->reg[kX86pEcx];
  const auto count = (std::int32_t)RD32(esp + 4u);
  const std::uint32_t first = RD32(esp + 8u);
  const std::uint32_t va = RD32(self + kSpVertices);
  if (count <= 0 || !va || !ships_sprite_setters(self) ||
      !ships_vertex_setters(va) ||
      (RD8(va + kVaStreamed) == 0u && RD8(va + kVaBlended) != 0u)) {
    return false;
  }
  const std::uint32_t format = RD32(va + kVaFormat);
  const bool turns = (format >> 24u & 1u) != 0u;
  const unsigned sizing = format >> 20u & 3u;
  const Storage to(va);
  if (sizing == 3u || !to.positions || !to.vertices ||
      (sizing != 0u && !to.sizes) || (turns && !to.turns) ||
      !to.holds((std::uint64_t)first + (std::uint32_t)count)) {
    return false;
  }

  const bool in_window = RD32(self + kSpSizeSpace) == 1u;
  const float *matrix = guest_memory_as<const float>(self + kSpMatrix);
  const float same_size =
      (float)((x87_real)(float)RDF32(self + kSpSize) * 0.5f);
  std::uint8_t *vertex = to.vertices +
                         (std::size_t)first * kCorners * to.stride +
                         RD8(va + kVaPositionAt);
  const std::uint8_t *const from = vertex;
  for (std::uint32_t i = first; i != first + (std::uint32_t)count; i++) {
    const float *position = to.positions + (std::size_t)i * 3u;
    float centre[3];
    if (in_window) {
      sprite_window_centre(position, matrix, centre);
    } else {
      ig_transform_point(centre, position, matrix);
    }
    SpriteShape shape{{same_size, same_size}, turns ? to.turns[i] : 0.0f};
    if (sizing == 1u) {
      shape.half[0] = shape.half[1] = to.sizes[i];
    } else if (sizing == 2u) {
      shape.half[0] = to.sizes[(std::size_t)i * 2u];
      shape.half[1] = to.sizes[(std::size_t)i * 2u + 1u];
    }
    float corners[kCorners][3];
    sprite_corners(centre, shape, corners);
    for (const auto &corner : corners) {
      std::memcpy(vertex, corner, sizeof corner);
      vertex += to.stride;
    }
  }
  to.changed();

  if (s_verify) {
    Written written;
    written.add(from, (std::size_t)count * kCorners * to.stride -
                          RD8(va + kVaPositionAt));
    CPU guest = *C;
    x86_guest_body(&guest, kModule, iggfx::igPointSpriteExt_drawSprites);
    written.require_same("sprites");
  } else {
    guest::GuestCall(*C).virtual_call(
        RD32(self + kSpContext), kDrawSlot,
        {kTriangles, (std::uint32_t)count * 2u, first * kCorners});
  }
  C->reg[kX86pEsp] = esp + 12u;
  return true;
}

void override_sprites(CPU *C) {
  if (!sprites_native(C)) {
    x86_guest_body(C, kModule, iggfx::igPointSpriteExt_drawSprites);
  }
}

__attribute__((constructor)) void point_sprites_register() {
  x86_register_override(kModule, iggfx::igParticleArray_setNonConstantParticle,
                        override_particles);
  x86_register_override(kModule, iggfx::igPointSpriteExt_drawSprites,
                        override_sprites);
}

} // namespace
} // namespace x2::native
