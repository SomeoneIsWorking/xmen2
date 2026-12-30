#include "party_catch_up_policy.hpp"

#include <algorithm>
#include <cmath>

namespace x2::native {

bool PartyCatchUp::stuck(std::uint32_t hero, const WorldPoint &at, float now) {
  const auto wait = std::ranges::find(waits_, hero, &Wait::hero);
  if (wait == waits_.end()) {
    waits_.push_back({hero, at, now, now});
    return false;
  }
  const float moved =
      std::hypot(at.x - wait->from.x, at.y - wait->from.y, at.z - wait->from.z);
  const float silence = now - wait->asked;
  if (moved > kMoved || silence > kSilence || silence < 0.0F) {
    *wait = {hero, at, now, now};
    return false;
  }
  wait->asked = now;
  if (now - wait->since < kStuckSeconds) {
    return false;
  }
  wait->since += kRetrySeconds;
  return true;
}

void PartyCatchUp::caught_up(std::uint32_t hero) {
  std::erase_if(waits_, [hero](const Wait &wait) { return wait.hero == hero; });
}

} // namespace x2::native
