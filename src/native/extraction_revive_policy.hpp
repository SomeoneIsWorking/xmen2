#ifndef X2_EXTRACTION_REVIVE_POLICY_HPP
#define X2_EXTRACTION_REVIVE_POLICY_HPP

/* The retail revive cost and whether the party can pay it. */

#include <span>
#include <string>

namespace x2::extraction {

/* The cheapest revive the game sells (0x004b8830). */
inline constexpr int kReviveCostFloor = 200;

/* One fallen hero's retail revive cost: max(200, 2 * level^2) (0x004b8830). */
int revive_cost(int level);

struct RevivePlan {
  enum class Outcome { NothingFallen, Insufficient, Affordable };

  Outcome outcome = Outcome::NothingFallen;
  int fallen = 0;
  int total = 0;
  int money = 0;
};

/* The sum over every fallen hero, judged against the party's money. */
RevivePlan plan_revive(std::span<const int> fallen_levels, int money);

/* The line a player reads: the offer, or why it cannot be taken. */
std::string offer_text(const RevivePlan &plan);

/* Where a hero stands against a pad. Beside it is off the pad, yet near enough
 * that a hero pushed over the edge has not left. */
enum class PadReach { Away, Beside, Touching };

/* From the hero's offset to the pad. */
PadReach pad_reach(float dx, float dy, float dz);

/* One visit to a pad: from the first touch until the whole party is away. */
class PadVisit {
public:
  enum class Change { None, Began, Ended };

  /* The closest reach of any hero to any pad. */
  Change update(PadReach closest);
  bool active() const { return active_; }

private:
  bool active_ = false;
};

} // namespace x2::extraction

#endif
