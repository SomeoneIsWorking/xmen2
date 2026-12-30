/*
 * automap_mesh_override.cpp -- XMen2.exe's builder of the map's vertices
 * (0x0059fa70) over automap_mesh.cpp.
 *
 * Locking the vertex array and ending it stay the guest's; the strips between
 * are native. THE CONTRACT is the vertices, the builder's globals, the two
 * calls, EAX and ESP: ECX, EDX and the x87 condition codes are scratch to the
 * virtual call that reaches it.
 *
 * It answers where x87_guest_order_applies() (x87_exact.h) and the fog is the
 * game's own. `automap.mesh=0` turns it off; `automap.mesh_verify` compares
 * every vertex with the guest body's and needs an exact host.
 */
#include "automap_mesh.hpp"
#include "x87_exact.h"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_memory.h"
#include "touch_menu_source.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <lucent/cvar_c.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;
using x2::guest::GuestCall;

constexpr const char *kModule = "XMen2.exe";
/* The deepest the replaced body pushes the x87 stack before its first pop. */
constexpr unsigned kPushes = 7u;
constexpr uint32_t kArgumentBytes = 12u;
constexpr uint32_t kNoStrip = 0xffffffffu;
constexpr uint32_t kDiscMode = 1u;
/* The vertex array's virtuals. */
constexpr uint32_t kLock = 0x08u;
constexpr uint32_t kEnd = 0x18u;
constexpr uint32_t kFogIsUnseen = 0x18u;

/* 0x0059fa70's `this`. */
struct AutoMapMesh {
  uint32_t unused_00[2];
  uint32_t origin_x, origin_y;
  uint32_t vertices;
  uint32_t strips; /* by cell, x major */
};
static_assert(sizeof(AutoMapMesh) == 0x18);

bool enabled() {
  static const bool on = lucent_cvar_flag("automap.mesh", 1) != 0;
  return on;
}
bool verifying() {
  static const bool on = x87_verify_requested("automap.mesh_verify") != 0;
  return on;
}

void build(const AutoMapMesh &mesh, const AutoMapFog &fog, AutoMapWriter &out) {
  const AutoMapView view{
      (float)RDF32(exe::g_AutoMapHeroX), (float)RDF32(exe::g_AutoMapHeroY),
      (float)RDF32(exe::g_AutoMapScale), (int32_t)RD32(exe::g_AutoMapCells),
      RD32(exe::g_AutoMapMode) == kDiscMode};
  const AutoMapCells across = automap_cells(
      view.hero_x, *guest_memory_as<const int16_t>(mesh.origin_x), view.reach);
  const AutoMapCells along = automap_cells(
      view.hero_y, *guest_memory_as<const int16_t>(mesh.origin_y), view.reach);
  AutoMapStrips strips(view, fog,
                       guest_memory_as<const AutoMapVertex>(mesh.vertices));
  for (int32_t x = across.first; x < across.last; x++) {
    for (int32_t y = along.first; y < along.last; y++) {
      const uint32_t cell = (uint32_t)(x * kAutoMapCellsPerSide + y);
      const uint32_t strip = RD32(mesh.strips + cell * 4u);
      if (strip != kNoStrip) {
        strips.add(guest_memory_as<const int16_t>(strip), out);
      }
    }
  }
}

/* The native build into host memory, then the guest's, vertex by vertex. */
void verify_against_guest(CPU *C, const AutoMapMesh &mesh,
                          const AutoMapFog &fog) {
  constexpr uint32_t kMost = 65536u;
  static std::vector<float> positions(kMost * 3u);
  static std::vector<uint32_t> colours(kMost);
  static uint64_t checked = 0;
  AutoMapWriter out{(uint8_t *)positions.data(),
                    (uint8_t *)colours.data(),
                    3u * sizeof(float),
                    sizeof(uint32_t),
                    0u,
                    kMost};
  build(mesh, fog, out);
  x86_guest_body(C, kModule, exe::AutoMapMesh_Build);
  const uint32_t count = RD32(exe::g_AutoMapVertexCount);
  const uint32_t capacity = RD32(exe::g_AutoMapVertexCapacity);
  const uint32_t position_stride = RD32(exe::g_AutoMapPositionStride);
  const uint32_t colour_stride = RD32(exe::g_AutoMapColourStride);
  const uint32_t position =
      RD32(exe::g_AutoMapPosition) - count * position_stride;
  const uint32_t colour = RD32(exe::g_AutoMapColour) - count * colour_stride;
  bool same = count == (out.count < capacity ? out.count : capacity);
  uint32_t i = 0;
  for (; same && i < count; i++) {
    float at[3];
    guest_memory_read(position + i * position_stride, at, sizeof at);
    same = std::memcmp(at, &positions[i * 3u], sizeof at) == 0 &&
           RD32(colour + i * colour_stride) == colours[i];
  }
  if (!same) {
    x2_log_error("automap.mesh_verify: the guest built %u vertices, the "
                 "native map %u; the first difference is at %u. "
                 "automap_mesh.cpp is wrong; not continuing.\n",
                 count, out.count, i);
    std::abort();
  }
  const uint64_t before = checked;
  checked += count;
  if ((before ^ checked) > before) {
    x2_log_info("automap.mesh_verify: %llu vertices match the guest body\n",
                (unsigned long long)checked);
  }
}

/* thiscall build(vertex array, _, _), ret 12. */
bool build_native(CPU *C) {
  if (!enabled() || !x87_guest_order_applies(&C->x87, kPushes)) {
    return false;
  }
  const uint32_t fog_address = GuestCall(*C).thiscall(exe::Fog_Get, 0u);
  const AutoMapFog &fog = *guest_memory_as<const AutoMapFog>(fog_address);
  if (RD32(fog.vtable + kFogIsUnseen) != exe::Fog_IsUnseen) {
    return false;
  }
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t array = RD32(esp + 4u);
  const AutoMapMesh &mesh =
      *guest_memory_as<const AutoMapMesh>(C->reg[kX86pEcx]);
  if (verifying()) {
    verify_against_guest(C, mesh, fog);
    return true;
  }
  WR32(exe::g_AutoMapVertexCount, 0u);
  GuestCall(*C).virtual_call(
      array, kLock,
      {exe::g_AutoMapPosition, exe::g_AutoMapColour, exe::g_AutoMapThird,
       exe::g_AutoMapPositionStride, exe::g_AutoMapColourStride,
       exe::g_AutoMapThirdStride, exe::g_AutoMapVertexCapacity});
  const uint32_t position = RD32(exe::g_AutoMapPosition);
  const uint32_t colour = RD32(exe::g_AutoMapColour);
  AutoMapWriter out{
      guest_memory_as<uint8_t>(position), guest_memory_as<uint8_t>(colour),
      RD32(exe::g_AutoMapPositionStride), RD32(exe::g_AutoMapColourStride),
      RD32(exe::g_AutoMapVertexCount),    RD32(exe::g_AutoMapVertexCapacity)};
  /* The writer steps host pointers by strides the guest chose. */
  const uint64_t vertices =
      out.capacity > out.count ? out.capacity - out.count : 0u;
  constexpr uint64_t kSpace = UINT64_C(1) << 32;
  if (position + vertices * out.position_stride + sizeof(float[3]) > kSpace ||
      colour + vertices * out.colour_stride + sizeof(uint32_t) > kSpace) {
    x2_log_error("automap: %u vertices of %u and %u bytes at 0x%08x and "
                 "0x%08x are not in guest memory.\n",
                 out.capacity, out.position_stride, out.colour_stride, position,
                 colour);
    std::abort();
  }
  const uint32_t first = out.count;
  build(mesh, fog, out);
  const uint32_t added = out.count - first;
  WR32(exe::g_AutoMapPosition, position + added * out.position_stride);
  WR32(exe::g_AutoMapColour, colour + added * out.colour_stride);
  WR32(exe::g_AutoMapVertexCount, out.count);
  C->reg[kX86pEax] = GuestCall(*C).virtual_call(array, kEnd, {1u, out.count});
  C->reg[kX86pEsp] = esp + 4u + kArgumentBytes;
  return true;
}

/* The game draws ten cells about the middle on the full-screen map, whatever
   the screen; a wide one shows more. */
void fill_screen() {
  const auto scale = (float)RDF32(exe::g_AutoMapScale);
  const auto plane = live_scene_plane();
  if (RD32(exe::g_AutoMapMode) != kDiscMode && scale > 0.0f && plane) {
    WR32(exe::g_AutoMapCells, (uint32_t)automap_screen_reach(
                                  plane->width(), plane->height(), scale));
  }
}

void override_build(CPU *C) {
  fill_screen();
  if (!build_native(C)) {
    x86_guest_body(C, kModule, exe::AutoMapMesh_Build);
  }
}

__attribute__((constructor)) void automap_mesh_register_override() {
  x86_register_override(kModule, exe::AutoMapMesh_Build, override_build);
}

} // namespace
} // namespace x2::native
