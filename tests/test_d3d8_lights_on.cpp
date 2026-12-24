/*
 * d3d8_state.h's set of lights that are on: a draw goes through exactly the
 * ones LightEnable turned on, in order, across the words that hold them.
 */
#include "d3d8_state.h"

#include <stdio.h>

#include <vector>

static std::vector<unsigned> lights_on(const D3D8State *s) {
  std::vector<unsigned> on;
  for (unsigned i = d3d8_light_next_on(s, 0u); i < D3D8_MAX_LIGHTS;
       i = d3d8_light_next_on(s, i + 1u)) {
    on.push_back(i);
  }
  return on;
}

static int expect(const D3D8State *s, const std::vector<unsigned> &want,
                  const char *what) {
  if (lights_on(s) == want) {
    return 0;
  }
  fprintf(stderr, "test_d3d8_lights_on: %s\n", what);
  return 1;
}

int main(void) {
  static D3D8State state;
  int fails = expect(&state, {}, "a new state has a light on");
  for (const unsigned light : {255u, 0u, 64u, 63u, 7u, 128u}) {
    d3d8_light_turn(&state, light, true);
  }
  d3d8_light_turn(&state, 7u, true);
  fails += expect(&state, {0u, 7u, 63u, 64u, 128u, 255u},
                  "the lights turned on are not the ones gone through");
  d3d8_light_turn(&state, 64u, false);
  d3d8_light_turn(&state, 255u, false);
  d3d8_light_turn(&state, 200u, false);
  fails += expect(&state, {0u, 7u, 63u, 128u},
                  "a light turned off is still gone through");
  for (unsigned light = 0; light < D3D8_MAX_LIGHTS; light++) {
    const bool on = light == 0u || light == 7u || light == 63u || light == 128u;
    fails += d3d8_light_is_on(&state, light) != on;
  }
  if (fails) {
    return 1;
  }
  puts("d3d8_lights_on: ok");
  return 0;
}
