#include "load_progress.h"

#include <cmath>

namespace x2::presentation {
namespace {

/* Files the game opened on the PC on 2026-12-24: from the first picture to the
   level with Continue, and for one level. */
constexpr float kStartFiles = 1400.0F;
constexpr float kLevelFiles = 500.0F;
/* A shorter load gets no bar. */
constexpr double kShownAfter = 1.0;
/* No file for this long: whatever this is, it is not a load any more. */
constexpr double kStalledAfter = 60.0;
/* Up to here the bar follows the count, above it only approaches the end. */
constexpr float kLinearUpTo = 0.85F;

} // namespace

void LoadProgress::begin(Kind kind, double now) {
  if (running_ && kind_ == Kind::Start)
    return;
  running_ = true;
  kind_ = kind;
  began_at_ = now;
  last_file_at_ = now;
  files_ = 0;
}

void LoadProgress::file_opened(double now) {
  if (!running_)
    return;
  files_++;
  last_file_at_ = now;
}

void LoadProgress::end() { running_ = false; }

std::optional<float> LoadProgress::shown(double now) const {
  if (!running_ || now - began_at_ < kShownAfter ||
      now - last_file_at_ > kStalledAfter)
    return std::nullopt;
  const float usual = kind_ == Kind::Start ? kStartFiles : kLevelFiles;
  const float done = static_cast<float>(files_) / usual;
  if (done <= kLinearUpTo)
    return done;
  constexpr float left = 1.0F - kLinearUpTo;
  return 1.0F - left * std::exp(-(done - kLinearUpTo) / left);
}

} // namespace x2::presentation
