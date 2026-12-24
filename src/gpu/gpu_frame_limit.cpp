#include "gpu_frame_limit.h"

#include "../config/environment.h"
#include "x2_log.h"

#include <atomic>
#include <cstdlib>

namespace x2::gpu {
namespace {

std::atomic<bool> limit_hit;

long configured_limit() {
  const char *text = config_override_get(x2::config::ConfigOverride::MaxFrames);
  const long limit = text && *text ? std::strtol(text, nullptr, 0) : -1;
  if (limit > 0)
    x2_log_error("gpu: X2_MAX_FRAMES=%ld -- the run will stop cleanly after "
                 "that many presented frames.\n",
                 limit);
  return limit;
}

} // namespace

void gpu_frame_limit_note(unsigned long frames_presented) {
  static const long limit = configured_limit();
  /* Said once: the limit is a level, not an edge. */
  if (limit <= 0 || static_cast<long>(frames_presented) < limit || limit_hit)
    return;
  x2_log_error("\ngpu: X2_MAX_FRAMES reached (%lu presented). Stopping; the "
               "reports follow.\n",
               frames_presented);
  limit_hit = true;
}

int gpu_frame_limit_reached(void) { return limit_hit; }

} // namespace x2::gpu
