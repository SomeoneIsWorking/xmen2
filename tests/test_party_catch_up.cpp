/* A hero left below a ledge is fetched once they have stood there for three
   seconds; one who is still walking, or was in view meanwhile, is not. */
#include "party_catch_up_policy.hpp"

#include <cstdio>

using x2::native::PartyCatchUp;
using x2::native::WorldPoint;

static int failures;

static void expect(const char *what, bool got, bool want) {
  if (got != want) {
    std::fprintf(stderr, "FAIL %s: got %d, want %d\n", what, got, want);
    failures++;
  }
}

/* Asks every tenth of a second from `from` to `until`, the hero walking at
   `speed` units a second; whether they ever counted as stuck. */
static bool ever_stuck(PartyCatchUp &party, unsigned hero, float from,
                       float until, float speed) {
  bool stuck = false;
  for (int tenth = 0; tenth < static_cast<int>((until - from) * 10.0F);
       ++tenth) {
    const float now = from + static_cast<float>(tenth) * 0.1F;
    stuck |= party.stuck(hero, WorldPoint{(now - from) * speed, 0, 0}, now);
  }
  return stuck;
}

int main() {
  PartyCatchUp party;
  expect("standing for under three seconds",
         ever_stuck(party, 1, 10.0F, 12.8F, 0), false);
  expect("standing on", ever_stuck(party, 1, 12.8F, 13.3F, 0), true);
  expect("no place was free, asked again at once",
         party.stuck(1, WorldPoint{}, 13.4F), false);
  expect("tried again a second later", ever_stuck(party, 1, 13.4F, 14.3F, 0),
         true);
  expect("another hero has their own wait",
         ever_stuck(party, 2, 13.0F, 15.0F, 0), false);
  party.caught_up(1);
  expect("fetched a moment ago", ever_stuck(party, 1, 14.4F, 16.0F, 0), false);
  expect("walking after the leader", ever_stuck(party, 3, 0, 20.0F, 100.0F),
         false);
  ever_stuck(party, 4, 0, 2.5F, 0);
  expect("in view for a while in between", ever_stuck(party, 4, 5.0F, 7.5F, 0),
         false);
  ever_stuck(party, 5, 100.0F, 102.5F, 0);
  expect("a level loaded with an earlier clock",
         ever_stuck(party, 5, 50.0F, 52.5F, 0), false);
  return failures != 0;
}
