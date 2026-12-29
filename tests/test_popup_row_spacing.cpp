/* The room between a question box's entries, and the pointer on them. */
#include "popup_row_spacing.hpp"

#include <cstdio>
#include <cstdlib>

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "test_popup_row_spacing:%d: %s failed\n", __LINE__, \
                   #c);                                                        \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

int main() {
  using x2::input::PopupRows;
  /* Three entries under a title have the whole gap: drawn at 282.5, 265.5 and
     248.5. The game looks for them at 284, 276 and 268, by whole heights. */
  const PopupRows three{300.0F, 100.0F, 8.5F, 17.5F, 16.0F, {8.5F, 8.5F, 8.5F}};
  CHECK(three.gap() == 8.5F);
  CHECK(three.retail_z(282.5F) == 284.0F);
  CHECK(three.retail_z(265.5F) == 276.0F);
  CHECK(three.retail_z(248.5F) == 268.0F);
  /* Every height from the first row to the last is some row's, half the room
     between two going to each. */
  CHECK(three.retail_z(274.5F) == 284.0F && three.retail_z(273.5F) == 276.0F);
  CHECK(three.retail_z(257.5F) == 276.0F && three.retail_z(256.5F) == 268.0F);
  CHECK(three.retail_z(120.0F) == 120.0F && three.retail_z(320.0F) == 320.0F);

  /* A full list takes only the room there is, and one without room none. */
  const PopupRows full{300.0F, 186.0F, 10.0F,
                       20.0F,  20.0F,  std::vector<float>(9u, 10.0F)};
  CHECK(full.gap() == 0.5F);
  const PopupRows over{300.0F, 200.0F, 10.0F,
                       20.0F,  20.0F,  std::vector<float>(9u, 10.0F)};
  CHECK(over.gap() == 0.0F && over.retail_z(271.0F) == 270.0F);
  CHECK(PopupRows{}.gap() == 0.0F && PopupRows{}.retail_z(5.0F) == 5.0F);
  std::puts("test_popup_row_spacing: passed");
  return 0;
}
