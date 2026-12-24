#include "translation_frames.hpp"

#include <cstdio>
#include <cstdlib>

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #c);                          \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

int main() {
  constexpr std::uint64_t ms = 1'000'000;
  x2::native::TranslationFrames frames;
  frames.frame(16 * ms, 1000, 500 * ms); /* loading: not slow */
  frames.take();

  frames.frame(16 * ms, 1000, 500 * ms); /* nothing new */
  frames.frame(30 * ms, 1000, 500 * ms); /* slow by itself */
  frames.frame(30 * ms, 1040, 510 * ms); /* slow because of 10 ms */
  frames.frame(60 * ms, 1050, 511 * ms); /* slow, 1 ms of it */
  const auto got = frames.take();
  CHECK(got.frames == 4 && got.blocks == 50 && got.translate_ns == 11 * ms);
  CHECK(got.slow == 3 && got.slow_translating == 2);
  CHECK(got.slow_by_translating == 1);
  CHECK(got.slow_ns == 120 * ms && got.slow_translate_ns == 11 * ms);
  CHECK(frames.take().frames == 0);
  return 0;
}
