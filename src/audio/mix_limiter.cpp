#include "mix_limiter.h"

#include <algorithm>
#include <cmath>

namespace x2::audio {
namespace {

/* The gain stays put this long after a peak, longer than half a wave of the
   lowest note a speaker gives (20 Hz), so it does not follow single waves. */
constexpr float kHoldSeconds = 0.025F;
/* A mix this near full scale still needs the gain it has. */
constexpr float kStillLoud = 0.97F;
/* Then it comes back up by this time constant. */
constexpr float kReleaseSeconds = 0.15F;

} // namespace

void MixLimiter::apply(float *mix, int frames, int rate) {
  const int hold = static_cast<int>(kHoldSeconds * static_cast<float>(rate));
  const float keep =
      std::exp(-1.0F / (kReleaseSeconds * static_cast<float>(rate)));
  for (int i = 0; i < frames; ++i) {
    float &left = mix[i * 2];
    float &right = mix[(i * 2) + 1];
    const float peak = std::max(std::fabs(left), std::fabs(right));
    const float level = peak * (1.0F - m_cut);
    if (level > 1.0F) {
      m_cut = 1.0F - (1.0F / peak);
      m_held = hold;
    } else if (m_cut > 0.0F && level > kStillLoud) {
      m_held = hold;
    } else if (m_held > 0) {
      --m_held;
    } else {
      /* To nothing once 16 bits could not hold the difference. */
      m_cut = m_cut > 0.00001F ? m_cut * keep : 0.0F;
    }
    left = std::clamp(left * (1.0F - m_cut), -1.0F, 1.0F);
    right = std::clamp(right * (1.0F - m_cut), -1.0F, 1.0F);
  }
}

} // namespace x2::audio
