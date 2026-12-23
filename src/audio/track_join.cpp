#include "track_join.h"

#include <algorithm>
#include <cmath>

namespace x2::audio {

namespace {

/* At least a third of a millisecond: most joins are right again by then, and
   a line that short is not heard. */
constexpr size_t kFewest = 8;
constexpr size_t kMost = kTrackJoinFrames - 2;

/* The decoder is still on its way while each step is the largest there is. */
size_t wrong_frames(std::span<const uint8_t> codes, unsigned shift) {
  size_t count = 0;
  while (count < kMost && ((codes[count] >> shift) & 7U) == 7U) {
    ++count;
  }
  return std::clamp(count + 1, kFewest, kMost);
}

void draw_line(const std::array<StereoFrame, 2> &before,
               std::span<StereoFrame> piece, int16_t StereoFrame::*side,
               size_t count) {
  const auto length = static_cast<float>(count + 1);
  const float from = before[1].*side;
  const float to = piece[count].*side;
  const float leaving = (from - static_cast<float>(before[0].*side)) * length;
  const float arriving =
      (static_cast<float>(piece[count + 1].*side) - to) * length;
  for (size_t i = 0; i < count; ++i) {
    const float t = static_cast<float>(i + 1) / length;
    const float rest = 1.0F - t;
    const float at =
        (rest * rest * (((1.0F + (2.0F * t)) * from) + (t * leaving))) +
        (t * t * (((3.0F - (2.0F * t)) * to) - (rest * arriving)));
    piece[i].*side =
        static_cast<int16_t>(std::lround(std::clamp(at, -32768.0F, 32767.0F)));
  }
}

} // namespace

void mend_track_join(const std::array<StereoFrame, 2> &before,
                     std::span<StereoFrame> piece,
                     std::span<const uint8_t> codes) {
  if (piece.size() < kTrackJoinFrames || codes.size() < kTrackJoinFrames) {
    return;
  }
  draw_line(before, piece, &StereoFrame::left, wrong_frames(codes, 0));
  draw_line(before, piece, &StereoFrame::right, wrong_frames(codes, 4));
}

} // namespace x2::audio
