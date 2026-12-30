#include "last_seconds.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace x2::diagnostics {

namespace {
/* Fifteen seconds of sound are 2.6 MB of it. */
constexpr std::size_t kMaxBytes = std::size_t{8} << 20U;
constexpr int kChannels = 2;
} // namespace

void LastSeconds::picture(std::span<const std::uint8_t> bgra, int width,
                          int height, double now) {
  if constexpr (!kKept) {
    return;
  }
  const int rate = sound_rate_.load();
  std::unique_ptr<lucent::clip::Recorder> old; /* ends outside the lock */
  const std::scoped_lock held(lock_);
  if (!recorder_ || recorder_rate_ != rate) {
    old = std::move(recorder_);
    recorder_ = std::make_unique<lucent::clip::Recorder>(
        lucent::clip::RecorderOptions{.rate = kRate,
                                      .max_bytes = kMaxBytes,
                                      .audio_rate = rate,
                                      .audio_channels = kChannels});
    recorder_rate_ = rate;
  }
  recorder_->add_picture({.bytes = bgra,
                          .width = width,
                          .height = height,
                          .order = lucent::jpeg::Order::Bgra},
                         now);
}

void LastSeconds::sound(std::span<const float> samples, int rate) {
  if constexpr (!kKept) {
    return;
  }
  sound_rate_.store(rate);
  samples_.resize(samples.size());
  std::ranges::transform(samples, samples_.begin(), [](float sample) {
    return static_cast<std::int16_t>(
        std::lround(std::clamp(sample, -1.0F, 1.0F) * 32767.0F));
  });
  const std::scoped_lock held(lock_);
  if (recorder_ && recorder_rate_ == rate) {
    recorder_->add_audio(samples_);
  }
}

lucent::clip::Clip LastSeconds::clip() const {
  const std::scoped_lock held(lock_);
  return recorder_ ? recorder_->clip() : lucent::clip::Clip{};
}

void LastSeconds::clear() {
  const std::scoped_lock held(lock_);
  if (recorder_) {
    recorder_->clear();
  }
}

LastSeconds &last_seconds() {
  static LastSeconds kept;
  return kept;
}

} // namespace x2::diagnostics
