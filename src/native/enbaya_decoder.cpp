/* enbaya_decoder.hpp has the contract. */
#include "enbaya_decoder.hpp"

#include "x87_exact.h"

#include <cmath>

namespace x2::native {

void enbaya_step(EnbayaTrack &track, unsigned from, unsigned to, float step,
                 float time) {
  const EnbayaPose &before = track.pose[from];
  EnbayaPose &after = track.pose[to];
  for (unsigned i = 0; i < 4u; i++) {
    after.rotation[i] =
        (float)((x87_real)step * track.velocity[i] + before.rotation[i]);
  }
  for (unsigned i = 0; i < 3u; i++) {
    after.position[i] =
        (float)((x87_real)step * track.velocity[4u + i] + before.position[i]);
  }
  const x87_real x = after.rotation[0];
  const x87_real y = after.rotation[1];
  const x87_real z = after.rotation[2];
  const x87_real w = after.rotation[3];
  const x87_real scale = 1.0f / std::sqrt(x * x + y * y + z * z + w * w);
  after.rotation[0] = (float)(scale * x);
  after.rotation[1] = (float)(scale * y);
  after.rotation[2] = (float)(scale * z);
  after.rotation[3] = (float)(scale * w);
  after.time = time;
}

} // namespace x2::native
