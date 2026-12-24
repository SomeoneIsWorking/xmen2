#pragma once

#include <cstdint>

namespace x2::native {

/*
 * What translating new code cost the frames it fell into (issue 220): the
 * slow frames of a stretch, how many of them translated code, and how much of
 * their time that took. Fed once a frame with the engine's running totals.
 */
class TranslationFrames {
public:
  /* A frame counts as slow when it missed 60 a second by half a frame. */
  static constexpr std::uint64_t kSlowNs = 25'000'000;

  struct Stretch {
    std::uint64_t frames;
    std::uint64_t blocks;
    std::uint64_t translate_ns;
    std::uint64_t slow;
    std::uint64_t slow_translating;    /* slow ones that translated any */
    std::uint64_t slow_by_translating; /* not slow without it */
    std::uint64_t slow_ns;
    std::uint64_t slow_translate_ns;
  };

  void frame(std::uint64_t frame_ns, std::uint64_t blocks_total,
             std::uint64_t translate_ns_total);

  /* The frames since the last call. */
  Stretch take();

private:
  Stretch stretch_{};
  std::uint64_t blocks_ = 0;
  std::uint64_t translate_ns_ = 0;
};

} // namespace x2::native
