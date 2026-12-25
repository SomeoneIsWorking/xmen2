#include "extraction_revive_policy.hpp"

#include <algorithm>
#include <cmath>

namespace x2::extraction {

int revive_cost(int level) {
  return std::max(kReviveCostFloor, 2 * level * level);
}

RevivePlan plan_revive(std::span<const int> fallen_levels, int money) {
  RevivePlan plan;
  plan.money = money;
  plan.fallen = static_cast<int>(fallen_levels.size());
  for (const int level : fallen_levels) {
    plan.total += revive_cost(level);
  }
  if (plan.fallen == 0) {
    plan.outcome = RevivePlan::Outcome::NothingFallen;
  } else if (plan.total > money) {
    plan.outcome = RevivePlan::Outcome::Insufficient;
  } else {
    plan.outcome = RevivePlan::Outcome::Affordable;
  }
  return plan;
}

std::string offer_text(const RevivePlan &plan) {
  if (plan.outcome == RevivePlan::Outcome::NothingFallen) {
    return {};
  }
  std::string text =
      "Revive " + std::to_string(plan.fallen) +
      (plan.fallen == 1 ? " fallen hero: " : " fallen heroes: ") +
      std::to_string(plan.total);
  if (plan.outcome == RevivePlan::Outcome::Insufficient) {
    text += " (not enough money, you have " + std::to_string(plan.money) + ")";
  }
  return text;
}

PadReach pad_reach(float dx, float dy, float dz) {
  /* The pad's expt_trig touch box (extent -120 -120 0 120 120 72 on every
     map; no pad is rotated). The hero's height is not read, so its feet may
     stand up to the box's height below the pad and still overlap it. */
  constexpr float kHalfWidth = 120.0F;
  constexpr float kHeight = 72.0F;
  constexpr float kBeside = 2.0F;
  const float across = std::max(std::fabs(dx), std::fabs(dy)) / kHalfWidth;
  const float reach = std::max(across, std::fabs(dz) / kHeight);
  if (reach <= 1.0F) {
    return PadReach::Touching;
  }
  return reach <= kBeside ? PadReach::Beside : PadReach::Away;
}

PadVisit::Change PadVisit::update(PadReach closest) {
  if (!active_ && closest == PadReach::Touching) {
    active_ = true;
    return Change::Began;
  }
  if (active_ && closest == PadReach::Away) {
    active_ = false;
    return Change::Ended;
  }
  return Change::None;
}

} // namespace x2::extraction
