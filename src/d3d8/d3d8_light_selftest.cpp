#include "d3d8_light_selftest.h"
#include "../native/x2_log.h"

#include "d3d8_device.h"
#include "d3d8_selftest_call.h"
#include "d3d8_types.h"
#include "guest_heap.h"
#include "guest_memory.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { CONTROL_LIGHT_INDEX = 51 };

_Static_assert(D3D8_MAX_LIGHTS > CONTROL_LIGHT_INDEX,
               "the D3D8 light table must hold the stock game's slot 51");

namespace x2::d3d8 {

void d3d8_light_selftest_configure(D3D8State *state) {
  float *light = state->light[CONTROL_LIGHT_INDEX];

  ((uint32_t *)light)[0] = 3u; /* directional */
  light[1] = light[2] = light[3] = light[4] = 1.0f;
  light[16] = 0.0f;
  light[17] = 0.0f;
  light[18] = 1.0f;
  light[19] = 1000.0f;
  state->light_set[CONTROL_LIGHT_INDEX] = 1;
  d3d8_light_turn(state, CONTROL_LIGHT_INDEX, true);
}

int d3d8_light_selftest(void) {
  D3D8Object *device;
  uint32_t args[2], light_address;
  float *light, retained[3];
  uint32_t result;
  int fails = 0;

  x2_log_info("\n=== d3d8 light-slot selftest: stock index 51 through the "
              "device vtable ===\n");
  d3d8_device_install();
  device = d3d8_object_new(D3D8_IF_IDirect3DDevice8, NULL);
  if (!device) {
    x2_log_info("d3d8 light-slot selftest: FAILED -- no device object.\n");
    return 1;
  }

  /* D3DLIGHT8 is 26 dwords. The SetLight diagnostic also observes the
     engine record's adjacent original-position triplet at +0x68, so keep
     that tail addressable instead of manufacturing an unrelated warning. */
  light_address = guest_malloc((26u + 3u) * sizeof(uint32_t));
  if (!light_address) {
    x2_log_info("d3d8 light-slot selftest: FAILED -- guest light allocation "
                "failed.\n");
    return 1;
  }
  light = guest_memory_as<float>(light_address);
  memset(light, 0, (26u + 3u) * sizeof(uint32_t));
  ((uint32_t *)light)[0] = 3u; /* directional */
  light[1] = 0.25f;
  light[2] = 0.50f;
  light[3] = 0.75f;
  light[4] = 1.00f;
  light[18] = 1.0f;
  light[19] = 1000.0f;

  args[0] = CONTROL_LIGHT_INDEX;
  args[1] = light_address;
  result = d3d8_selftest_call(device, 44, args, 2); /* SetLight */
  if (result != D3D_OK ||
      !d3d8_last_setlight_diffuse(CONTROL_LIGHT_INDEX, retained) ||
      retained[0] != light[1] || retained[1] != light[2] ||
      retained[2] != light[3]) {
    x2_log_info("d3d8 light-slot selftest: FAILED -- SetLight(51) returned "
                "0x%08x or did not retain diffuse %.2f %.2f %.2f.\n",
                result, light[1], light[2], light[3]);
    fails++;
  }

  args[0] = CONTROL_LIGHT_INDEX;
  args[1] = 1;
  result = d3d8_selftest_call(device, 46, args, 2); /* LightEnable */
  if (result != D3D_OK) {
    x2_log_info("d3d8 light-slot selftest: FAILED -- LightEnable(51, TRUE) "
                "returned 0x%08x, not D3D_OK.\n",
                result);
    fails++;
  }

  x2_log_info(
      "d3d8 light-slot selftest: %s\n",
      fails ? "FAILED"
            : "PASSED -- SetLight and LightEnable accepted stock slot 51 and "
              "the draw-time witness retained its colour");
  return fails;
}

} // namespace x2::d3d8
