#include "game_limits.hpp"

#include "guest_modules.h"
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
  std::uint32_t original;
  std::uint32_t now;
};

constexpr std::array kLimits = {
    /* The full-screen map holds this many. Zoomed out it shows all of a level,
       which the original's number cut off. */
    Limit{"map vertices", exe::StreamGeometry_VertexCapacity, 0x2000u, 0x8000u},
};

} // namespace

bool game_limits_install() {
  for (const Limit &limit : kLimits) {
    const std::uint32_t at = exe_linked(limit.at);
    const std::uint32_t found = RD32(at);
    if (found != limit.original) {
      x2_log_error("game limits: %s at 0x%08x is %u, not the original's %u\n",
                   limit.what, limit.at, found, limit.original);
      return false;
    }
    WR32(at, limit.now);
  }
  return true;
}

} // namespace x2::native
