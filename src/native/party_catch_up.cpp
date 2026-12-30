/* A hero of the party who is left behind, off the screen, is put by the game on
   the leader's trail at a spot the player cannot see (0x00504720). While the
   leader stands still every spot near them is in view, so a hero who cannot
   walk there, as below a ledge, waits for as long as the leader does. A hero
   stuck like that takes a place in the formation instead, their own when it is
   free, or else the nearest free walkable spot beside the leader, by the game's
   own placing (0x00503860), which refuses a taken spot. */
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "party_catch_up_policy.hpp"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <lucent/log_c.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {

using x2::guest::GuestCall;
using x2::native::exe_linked;
using x2::native::WorldPoint;
namespace exe = x2::symbols::xmen2;

/* The minds' slot 0x258 finds one by the entity's index. */
constexpr std::uint32_t kMindByIndex = 0x258u;
constexpr std::uint32_t kFormationSlots = 4u;
/* The walking grid: whether it has a spot, and the middle of the spot's cell
   a little above the floor. A cell is 40 units. */
constexpr std::uint32_t kGridHas = 0x28u;
constexpr std::uint32_t kGridCell = 0x2cu;
constexpr float kCell = 40.0F;
constexpr float kGridAboveFloor = 5.0F;
constexpr float kSameFloor = 3.0F;
constexpr std::uint32_t kEntityMind = 0x7dcu;
constexpr std::uint32_t kEntityHandle = 0x1cu;
constexpr std::uint32_t kEntityPosition = 0x20u;
constexpr std::uint32_t kEntityPut = 0x150u;
/* The game owner's slot for the game time. */
constexpr std::uint32_t kGameTime = 0x160u;

x2::native::PartyCatchUp g_catch_up;

WorldPoint point(std::uint32_t at) {
  return {static_cast<float>(RDF32(at)), static_cast<float>(RDF32(at + 4u)),
          static_cast<float>(RDF32(at + 8u))};
}

float game_time(const CPU &cpu) {
  GuestCall call(cpu);
  call.virtual_call(call.cdecl_call(exe_linked(exe::GameOwner_Get)), kGameTime);
  return static_cast<float>(call.x87_result());
}

/* A follower to be put beside the leader; `out` receives where. */
class Placing {
public:
  Placing(const CPU &cpu, std::uint32_t trail, std::uint32_t out,
          std::uint32_t follower, std::uint32_t leader)
      : cpu_(cpu), trail_(trail), out_(out), follower_(follower),
        leader_(leader),
        grid_(call().cdecl_call(exe_linked(exe::WalkGrid_Get))) {}

  bool done() { return in_formation() || beside_leader(); }

private:
  GuestCall call() const { return GuestCall(cpu_); }

  /* At `out_`, unless something stands there. Retail leaves the hero hanging
     above the spot until they next move, out of sight; this one is in view, so
     on the leader's own floor they stand as the leader does. */
  bool place() {
    if ((call().thiscall(exe_linked(exe::PartyTrail_Place), trail_,
                         {out_, follower_, leader_ + kEntityPosition, 1u, 0u}) &
         0xffu) == 0u) {
      return false;
    }
    const WorldPoint spot = point(out_);
    const float floor = point(leader_ + kEntityPosition).z;
    if (std::fabs(spot.z - kGridAboveFloor - floor) < kSameFloor) {
      write({spot.x, spot.y, floor});
      call().virtual_call(follower_, kEntityPut, {out_});
    }
    return true;
  }

  void write(const WorldPoint &at) {
    WRF32(out_, at.x);
    WRF32(out_ + 4u, at.y);
    WRF32(out_ + 8u, at.z);
  }

  /* The follower's own place in the formation, or the next free one. */
  bool in_formation() {
    const std::uint32_t mind =
        call().virtual_call(call().cdecl_call(exe_linked(exe::Minds_Get)),
                            kMindByIndex, {RD32(follower_ + kEntityMind)});
    if (!mind) {
      return false;
    }
    const std::uint32_t leader = RD32(leader_ + kEntityHandle);
    const std::uint32_t own =
        call().thiscall(exe_linked(exe::PartyMind_FormationSlot), mind,
                        {leader, RD32(follower_ + kEntityHandle)});
    for (std::uint32_t turn = 0; turn < kFormationSlots; ++turn) {
      call().thiscall(exe_linked(exe::PartyMind_FormationSpot), mind,
                      {leader, out_, (own + turn) % kFormationSlots});
      if (place()) {
        return true;
      }
    }
    return false;
  }

  /* The cells round the leader, the nearest ring first. */
  bool beside_leader() {
    const WorldPoint from = point(leader_ + kEntityPosition);
    std::array<bool, kWays.size()> open;
    open.fill(true);
    for (int ring = 1; ring <= kRings; ++ring) {
      for (std::size_t way = 0; way < kWays.size(); ++way) {
        open[way] = open[way] && walkable(from, kWays[way], ring);
        if (open[way] && place()) {
          return true;
        }
      }
    }
    return false;
  }

  /* Whether the cell `ring` steps that way is ground at the leader's height,
     its middle then being in `out_`. */
  bool walkable(const WorldPoint &from, const std::array<float, 2> &way,
                int ring) {
    const float reach = kCell * static_cast<float>(ring);
    write({from.x + way[0] * reach, from.y + way[1] * reach, from.z});
    if ((call().virtual_call(grid_, kGridHas, {out_}) & 0xffu) == 0u) {
      return false;
    }
    call().virtual_call(grid_, kGridCell, {out_, out_});
    return std::fabs(point(out_).z - from.z) < kCell;
  }

  static constexpr std::array<std::array<float, 2>, 8> kWays{
      {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}};
  static constexpr int kRings = 5;

  const CPU &cpu_;
  std::uint32_t trail_;
  std::uint32_t out_;
  std::uint32_t follower_;
  std::uint32_t leader_;
  std::uint32_t grid_;
};

} // namespace

extern "C" void x2_override_00504720(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  const std::uint32_t trail = cpu->reg[kX86pEcx];
  const std::uint32_t out = RD32(esp + 4u);
  const std::uint32_t follower = RD32(esp + 12u);
  const std::uint32_t leader = RD32(esp + 16u) - kEntityPosition;
  x86_guest_body(cpu, "XMen2.exe", exe::PartyTrail_PlaceFollower);
  const std::uint32_t handle = RD32(follower + kEntityHandle);
  if ((cpu->reg[kX86pEax] & 0xffu) != 0u) {
    g_catch_up.caught_up(handle);
    return;
  }
  const WorldPoint from = point(follower + kEntityPosition);
  if (!g_catch_up.stuck(handle, from, game_time(*cpu)) ||
      !Placing(*cpu, trail, out, follower, leader).done()) {
    return;
  }
  g_catch_up.caught_up(handle);
  const WorldPoint to = point(out);
  lucent_log_info("party",
                  "hero %08x was stuck at %.0f %.0f %.0f, now at %.0f %.0f "
                  "%.0f beside the leader",
                  handle, static_cast<double>(from.x),
                  static_cast<double>(from.y), static_cast<double>(from.z),
                  static_cast<double>(to.x), static_cast<double>(to.y),
                  static_cast<double>(to.z));
  cpu->reg[kX86pEax] |= 1u;
}

__attribute__((constructor)) static void x2_party_catch_up_register(void) {
  x86_register_override("XMen2.exe", exe::PartyTrail_PlaceFollower,
                        x2_override_00504720);
}
