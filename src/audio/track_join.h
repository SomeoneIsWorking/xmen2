#ifndef X2_TRACK_JOIN_H
#define X2_TRACK_JOIN_H

#include <array>
#include <cstdint>
#include <span>

namespace x2::audio {

struct StereoFrame {
  int16_t left = 0;
  int16_t right = 0;
};

/* Combat music is two stereo tracks cut into pieces that take turns in one IMA
   ADPCM stream. The stream's decoder comes to each piece from the other
   track's last sound and needs a few frames to get to where this track is:
   heard as a click at every piece.

   `piece` is the start of a decoded piece, `codes` its ADPCM bytes (one a
   frame, left in the low half) and `before` the last two frames of the same
   track. The frames the decoder spent on its way are drawn anew as a smooth
   line from `before` to the first right ones. */
void mend_track_join(const std::array<StereoFrame, 2> &before,
                     std::span<StereoFrame> piece,
                     std::span<const uint8_t> codes);

/* How many frames of a piece it reads and may write. */
constexpr size_t kTrackJoinFrames = 18;

} // namespace x2::audio

#endif
