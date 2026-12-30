/* automap_mesh.cpp against a hand-worked map: which vertices a strip gives,
   where they land, and the colour of seen, bordering, unseen, fading and
   out-of-reach ground. */
#include "automap_mesh.hpp"

#include <cstdio>
#include <cstring>

using namespace x2::native;

static int failures;

static void expect(const char *what, double got, double want) {
  if (got != want) {
    fprintf(stderr, "FAIL %s: got %.9g, want %.9g\n", what, got, want);
    failures++;
  }
}

/* Everything seen but the cells the case marks. */
static AutoMapFog seen_fog() {
  AutoMapFog fog;
  std::memset(&fog, 0, sizeof fog);
  return fog;
}

static void hide(AutoMapFog &fog, int column, int row) {
  const int bit = row * 82 + column;
  fog.unseen[bit / 32] |= 1u << (bit % 32);
}

struct Built {
  float at[16][3];
  uint32_t colour[16];
  AutoMapWriter writer(uint32_t capacity) {
    return {(uint8_t *)at, (uint8_t *)colour, 12u, 4u, 0u, capacity};
  }
};

static void test_fog() {
  AutoMapFog fog = seen_fog();
  hide(fog, 3, 40);
  expect("inside the cell", automap_unseen(fog, 360, 4800), 1);
  expect("the cell is centred", automap_unseen(fog, 419, 4741), 1);
  expect("past its side", automap_unseen(fog, 421, 4800), 0);
  fog.origin_x = 2;
  expect("the origin moves it", automap_unseen(fog, 600, 4800), 1);
  std::memset(fog.unseen, 0xff, sizeof fog.unseen);
  expect("off the map is seen", automap_unseen(fog, -900, 4800), 0);
}

static void test_cells() {
  const AutoMapCells middle = automap_cells(4800.0f, 0, 8);
  expect("first cell", middle.first, 12);
  expect("last cell", middle.last, 28);
  const AutoMapCells low = automap_cells(240.0f, 0, 8);
  expect("clamped low", low.first, 0);
  const AutoMapCells high = automap_cells(9600.0f, 0, 8);
  expect("clamped high", high.last, 40);
}

/* The game's scale at half size on a 21:9 screen: its corner is 487 units off,
   23.2 cells of 21, and the cell the hero stands in may lose nearly one. */
static void test_reach_fills_a_wide_screen() {
  const int32_t reach = automap_screen_reach(896.0f, 384.0f, 0.0875f);
  const AutoMapCells cells = automap_cells(30.0f * 240.0f - 1.0f, 0, reach);
  expect("to the lower corner", cells.first <= 29 - 24, true);
  const AutoMapCells low = automap_cells(240.0f - 1.0f, 0, reach);
  expect("to the upper corner", low.last >= 1 + 24, true);
}

static void test_strips() {
  const AutoMapVertex vertices[] = {{1000, 2000, 0x80112233u},
                                    {1240, 2000, 0x80112233u},
                                    {1000, 2480, 0x80112233u}};
  const int16_t first[] = {2, 0, 1};
  const int16_t second[] = {1, 2};
  const AutoMapView view{1000.0f, 2000.0f, 0.5f, 8, true};
  const AutoMapFog fog = seen_fog();
  Built built;
  AutoMapWriter out = built.writer(16u);
  AutoMapStrips strips(view, fog, vertices);
  strips.add(first, out);
  strips.add(second, out);
  expect("two strips and their join", out.count, 5);
  expect("x about the hero, scaled", built.at[1][0], 120.0);
  expect("flat", built.at[1][1], 0.0);
  expect("y becomes z", built.at[4][2], 240.0);
  expect("own colour near the hero", built.colour[0], 0x80112233u);
  expect("join leaves the first strip", built.at[2][0], 120.0);
  expect("join enters the second", built.at[3][2], 240.0);
  expect("the join is unseen", built.colour[2] | built.colour[3], 0);

  AutoMapWriter full = built.writer(1u);
  AutoMapStrips again(view, fog, vertices);
  again.add(first, full);
  expect("a full array takes no more", full.count, 1);
}

static uint32_t colour_at(int16_t x, bool disc, const AutoMapFog &fog) {
  const AutoMapVertex vertex[] = {{x, 4800, 0xc8abcdefu}};
  const int16_t strip[] = {1, 0};
  const AutoMapView view{0.0f, 4800.0f, 0.05f, 8, disc};
  Built built;
  AutoMapWriter out = built.writer(16u);
  AutoMapStrips(view, fog, vertex).add(strip, out);
  return built.colour[0];
}

static void test_colours() {
  const AutoMapFog seen = seen_fog();
  /* The rim is 7 cells, 1680 units; the fade takes the last cell. */
  expect("before the fade", colour_at(1440, true, seen), 0xc8abcdefu);
  /* Half way: 200 * (1 - 0.5^8) = 199.2. */
  expect("half way through it", colour_at(1560, true, seen), 0xc7abcdefu);
  expect("at the rim", colour_at(1680, true, seen) >> 24, 0);
  expect("past the rim", colour_at(1800, true, seen), 0x00abcdefu);
  expect("the overlay has no rim", colour_at(1800, false, seen), 0xc8abcdefu);
  AutoMapFog fog = seen_fog();
  hide(fog, 10, 40);
  expect("unseen", colour_at(1200, true, fog), 0x000000ffu);
  expect("beside it", colour_at(960, true, fog), 0xc8000077u);
  expect("further on", colour_at(720, true, fog), 0xc8abcdefu);
}

int main() {
  test_fog();
  test_cells();
  test_reach_fills_a_wide_screen();
  test_strips();
  test_colours();
  if (failures == 0) {
    printf("automap_mesh: all checks passed\n");
  }
  return failures ? 1 : 0;
}
