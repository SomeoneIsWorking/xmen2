/* The mix never leaves full scale, keeps its shape when it is too loud, and is
   left alone when it is not. */
#include "mix_limiter.h"

#include <cassert>
#include <cmath>
#include <vector>

namespace {

constexpr int kRate = 22050;

std::vector<float> tone(float level, float hertz, int frames) {
  std::vector<float> mix(static_cast<size_t>(frames) * 2U);
  for (int i = 0; i < frames; ++i) {
    const float at = std::sin(6.2831853F * hertz * static_cast<float>(i) /
                              static_cast<float>(kRate));
    mix[static_cast<size_t>(i) * 2U] = level * at;
    mix[(static_cast<size_t>(i) * 2U) + 1U] = level * at * 0.5F;
  }
  return mix;
}

void quiet_is_untouched() {
  x2::audio::MixLimiter limiter;
  const std::vector<float> before = tone(0.99F, 440.0F, kRate);
  std::vector<float> after = before;
  limiter.apply(after.data(), kRate, kRate);
  assert(after == before);
}

void loud_keeps_its_shape() {
  x2::audio::MixLimiter limiter;
  const std::vector<float> before = tone(3.0F, 60.0F, kRate);
  std::vector<float> after = before;
  /* In the pieces the device asks for: the gain carries over. */
  for (int at = 0; at < kRate; at += 441) {
    limiter.apply(after.data() + (static_cast<size_t>(at) * 2U), 441, kRate);
  }
  const int settled = kRate / 50;
  for (int i = 0; i < kRate; ++i) {
    const size_t left = static_cast<size_t>(i) * 2U;
    assert(std::fabs(after[left]) <= 1.0F);
    if (i >= settled) {
      assert(std::fabs(after[left] - (before[left] / 3.0F)) < 0.001F);
      assert(std::fabs(after[left + 1U] - (after[left] * 0.5F)) < 0.001F);
    }
  }
}

void comes_back_after_the_noise() {
  x2::audio::MixLimiter limiter;
  std::vector<float> loud = tone(4.0F, 200.0F, kRate / 10);
  limiter.apply(loud.data(), kRate / 10, kRate);
  std::vector<float> waiting = tone(0.2F, 200.0F, kRate * 3);
  limiter.apply(waiting.data(), kRate * 3, kRate);
  const std::vector<float> before = tone(0.9F, 200.0F, kRate / 10);
  std::vector<float> after = before;
  limiter.apply(after.data(), kRate / 10, kRate);
  assert(after == before);
}

} // namespace

int main() {
  quiet_is_untouched();
  loud_keeps_its_shape();
  comes_back_after_the_noise();
  return 0;
}
