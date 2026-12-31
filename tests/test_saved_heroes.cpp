/* Added heroes come back from a save as they were, and a save without them, an
   older one above all, never gives a hero somebody else's values. */
#include "saved_heroes.hpp"

#include <cstdio>
#include <cstdlib>

using namespace x2::mods;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

using Bytes = std::vector<std::uint8_t>;

/* The game's buffer after `save` was written over what was in `buffer`. */
static void write(Bytes &buffer, const Bytes &save,
                  const std::vector<SavedHero> &heroes) {
  const Bytes section = heroes_section(save, heroes);
  std::copy(save.begin(), save.end(), buffer.begin());
  std::copy(section.begin(), section.end(),
            buffer.begin() + static_cast<std::ptrdiff_t>(save.size()));
}

int main() {
  const std::vector<SavedHero> two{{"Cable", {1, 2, 3}, 0},
                                   {"X-23", Bytes(700, 9), 0}};
  Bytes buffer(4000, 0);

  /* An older save has no such part. */
  write(buffer, Bytes(900, 5), {});
  CHECK(heroes_saved(buffer).empty());

  write(buffer, Bytes(1000, 7), two);
  const auto read = heroes_saved(buffer);
  CHECK(read.size() == 2u);
  CHECK(read[0].name == "Cable" && read[0].bytes == two[0].bytes);
  CHECK(read[1].name == "X-23" && read[1].bytes == two[1].bytes);
  CHECK(buffer[read[0].at] == 1u && buffer[read[1].at + 699u] == 9u);

  /* The game, or an older version of the port, writes the next save over it
     and leaves the heroes of the last one behind. */
  Bytes left = buffer;
  write(left, Bytes(800, 8), {});
  CHECK(heroes_saved(left).empty());
  /* The next one with heroes in the same place counts, not the last. */
  write(left, Bytes(600, 8), {two[0]});
  CHECK(heroes_saved(left).size() == 1u);

  /* A damaged file. */
  buffer.resize(1500);
  CHECK(heroes_saved(buffer).empty());
}
