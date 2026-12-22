/* enbaya_decoder.cpp: a track moved by its velocity, forward and back. */
#include "enbaya_decoder.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace x2::native;

static int failures;

static void expect(const char *what, float got, double want) {
  if (!(std::fabs(got - want) <= 1e-6)) {
    fprintf(stderr, "FAIL %s: got %.9g, want %.9g\n", what, (double)got, want);
    failures++;
  }
}

int main() {
  EnbayaTrack track;
  std::memset(&track, 0, sizeof track);
  track.pose[0].rotation[3] = 1.0f;
  track.pose[0].position[0] = 10.0f;
  track.velocity[0] = 1.5f; /* x of the rotation: 0.75 after half a second */
  track.velocity[4] = 4.0f;
  track.changes = 0x11;
  enbaya_step(track, 0, 1, 0.5f, 2.0f);
  /* (0.75, 0, 0, 1) has length 1.25. */
  expect("rotation made unit", track.pose[1].rotation[0], 0.6);
  expect("its w too", track.pose[1].rotation[3], 0.8);
  expect("position moved", track.pose[1].position[0], 12.0);
  expect("time set", track.pose[1].time, 2.0);
  expect("the start is kept", track.pose[0].position[0], 10.0);
  expect("so is its time", track.pose[0].time, 0.0);
  enbaya_step(track, 1, 0, -0.5f, 1.5f);
  expect("and back", track.pose[0].position[0], 10.0);
  if (failures == 0) {
    printf("enbaya_decoder: all checks passed\n");
  }
  return failures ? 1 : 0;
}
