#pragma once

#include <lucent/clip.h>
#include <lucent/clip_recorder.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

/* The last seconds of the game as small pictures and sound, kept in memory for
   a bug report. The video thread hands in pictures and reads the clip; the
   sound comes from the thread that mixes it. */
namespace x2::diagnostics {

class LastSeconds {
public:
  /* Reports are asked for with a key, so a phone or a browser page, which
     have none, keep nothing. */
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
  static constexpr bool kKept = false;
#else
  static constexpr bool kKept = true;
#endif
  static constexpr int kRate = 15; /* pictures a second */
  /* The box a picture is made to fit. */
  static constexpr std::uint32_t kWidth = 480;
  static constexpr std::uint32_t kHeight = 270;

  /* BGRA, four bytes a pixel, shown at `now` seconds. */
  void picture(std::span<const std::uint8_t> bgra, int width, int height,
               double now);
  /* Interleaved stereo as it is played, -1 to 1. */
  void sound(std::span<const float> samples, int rate);
  lucent::clip::Clip clip() const;
  /* What is kept has been reported, and the game stood still meanwhile. */
  void clear();

private:
  mutable std::mutex lock_; /* recorder_ */
  std::unique_ptr<lucent::clip::Recorder> recorder_;
  int recorder_rate_ = 0;
  std::atomic<int> sound_rate_{0};
  std::vector<std::int16_t> samples_; /* the mixing thread's */
};

/* The process's one. */
LastSeconds &last_seconds();

} // namespace x2::diagnostics
