#include "translation_frames.hpp"

#include <algorithm>
#include <utility>

namespace x2::native {

void TranslationFrames::frame(std::uint64_t frame_ns,
                              std::uint64_t blocks_total,
                              std::uint64_t translate_ns_total) {
  const std::uint64_t blocks =
      blocks_total - std::exchange(blocks_, blocks_total);
  const std::uint64_t spent =
      translate_ns_total - std::exchange(translate_ns_, translate_ns_total);
  stretch_.frames++;
  stretch_.blocks += blocks;
  stretch_.translate_ns += spent;
  if (frame_ns <= kSlowNs) {
    return;
  }
  stretch_.slow++;
  stretch_.slow_ns += frame_ns;
  stretch_.slow_translate_ns += spent;
  stretch_.slow_translating += blocks != 0;
  stretch_.slow_by_translating +=
      frame_ns - std::min(spent, frame_ns) <= kSlowNs;
}

TranslationFrames::Stretch TranslationFrames::take() {
  return std::exchange(stretch_, {});
}

} // namespace x2::native
