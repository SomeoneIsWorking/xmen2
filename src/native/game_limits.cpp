#include "game_limits.hpp"

#include "guest_modules.h"
#include "more_heroes.hpp"
#include "x2_log.h"
#include "x86rt.h"
#include "xmen2_symbols.hpp"

#include <array>
#include <cstdint>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;

struct Limit {
  const char *what;
  std::uint32_t at;
  /* How many bytes the instruction holds it in. */
  std::uint32_t bytes;
  std::uint32_t original;
  std::uint32_t now;
};

constexpr std::array kLimits = {
    /* The full-screen map holds this many. Zoomed out it shows all of a level,
       which the original's number cut off. */
    Limit{"map vertices", exe::StreamGeometry_VertexCapacity, 4u, 0x2000u,
          0x8000u},
    /* Gear: compared with in two bytes, shown from one, which is signed. The
       stash shares 128 rows of text with the page it is on. */
    Limit{"gear carried, picked up", exe::Gear_PickUpCarriedLimit, 2u, 20u,
          40u},
    Limit{"gear carried, bought", exe::Gear_BuyCarriedLimit, 2u, 20u, 40u},
    Limit{"gear carried, taken out", exe::Gear_TransferCarriedLimit, 2u, 20u,
          40u},
    Limit{"gear carried, gear taken out", exe::Gear_TransferCarriedLimitGear,
          2u, 20u, 40u},
    Limit{"gear carried, shown in the shop", exe::Gear_ShopCarriedShown, 1u,
          20u, 40u},
    Limit{"gear carried, shown for the team", exe::Gear_TeamCarriedShown, 1u,
          20u, 40u},
    Limit{"gear stored", exe::Gear_StashLimit, 2u, 60u, 120u},
    Limit{"gear stored, shown", exe::Gear_StashShown, 1u, 60u, 120u},
};

std::uint32_t read(std::uint32_t at, std::uint32_t bytes) {
  return bytes == 4u ? RD32(at) : bytes == 2u ? RD16(at) : RD8(at);
}

void write(std::uint32_t at, std::uint32_t bytes, std::uint32_t value) {
  if (bytes == 4u)
    WR32(at, value);
  else if (bytes == 2u)
    WR16(at, static_cast<std::uint16_t>(value));
  else
    WR8(at, static_cast<std::uint8_t>(value));
}

} // namespace

bool game_limits_install() {
  for (const Limit &limit : kLimits) {
    const std::uint32_t at = exe_linked(limit.at);
    const std::uint32_t found = read(at, limit.bytes);
    if (found != limit.original) {
      x2_log_error("game limits: %s at 0x%08x is %u, not the original's %u\n",
                   limit.what, limit.at, found, limit.original);
      return false;
    }
    write(at, limit.bytes, limit.now);
  }
  return more_heroes_install();
}

} // namespace x2::native
