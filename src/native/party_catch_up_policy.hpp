#ifndef X2_PARTY_CATCH_UP_POLICY_HPP
#define X2_PARTY_CATCH_UP_POLICY_HPP

#include <cstdint>
#include <vector>

/* When a hero left behind counts as stuck. Guest thread. */
namespace x2::native {

struct WorldPoint {
  float x = 0.0F;
  float y = 0.0F;
  float z = 0.0F;
};

class PartyCatchUp {
public:
  /* The game found nowhere out of sight to put `hero` (an entity handle), who
     is behind and off the screen, at `now` seconds of game time. True once the
     hero has got nowhere for kStuckSeconds, then every kRetrySeconds. */
  bool stuck(std::uint32_t hero, const WorldPoint &at, float now);
  /* The hero has been put beside the leader. */
  void caught_up(std::uint32_t hero);

  static constexpr float kStuckSeconds = 3.0F;
  static constexpr float kRetrySeconds = 1.0F;
  /* A hero farther than this from where the wait began is still walking. */
  static constexpr float kMoved = 40.0F;
  /* The game asks about a hero left behind every frame or few; a longer
     silence means they were on the screen or busy meanwhile. */
  static constexpr float kSilence = 1.0F;

private:
  struct Wait {
    std::uint32_t hero;
    WorldPoint from;
    float since;
    float asked;
  };
  std::vector<Wait> waits_;
};

} // namespace x2::native

#endif
