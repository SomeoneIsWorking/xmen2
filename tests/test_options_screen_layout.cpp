/* Where Options puts its parts, at the shapes of window it is shown in. */
#include "list_window.hpp"
#include "options_screen_layout.hpp"

#include <cstdio>
#include <cstdlib>

using namespace x2::input;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

static bool inside(const SceneBox &in, const SceneBox &out) {
  return in.left >= out.left - 0.01F && in.right <= out.right + 0.01F &&
         in.bottom >= out.bottom - 0.01F && in.top <= out.top + 0.01F;
}

static bool apart(const SceneBox &a, const SceneBox &b) {
  return a.right <= b.left + 0.01F || b.right <= a.left + 0.01F ||
         a.top <= b.bottom + 0.01F || b.top <= a.bottom + 0.01F;
}

/* A plane `width` wide and 480 tall about 0, the title at its left. */
static OptionsScreenInput plane(float width) {
  OptionsScreenInput in;
  in.plane_left = -0.5F * width;
  in.plane_right = 0.5F * width;
  in.title_left = in.plane_left + 20.0F;
  in.title_right = in.title_left + 190.0F;
  in.title_top = 230.0F;
  in.title_bottom = 190.0F;
  in.footer_top = -200.0F;
  in.text = 13.0F;
  in.finger = 40.0F;
  in.topics = 6;
  in.lines = 50;
  return in;
}

static void parts_stay_apart() {
  for (const float width : {640.0F, 853.0F, 1055.0F}) {
    for (const bool touch : {false, true}) {
      for (const bool picture : {false, true}) {
        OptionsScreenInput in = plane(width);
        in.touch = touch;
        in.picture = picture;
        const OptionsScreenLayout out = layout_options_screen(in);
        CHECK(out.topics.size() == 6u);
        CHECK(out.panel.right <= in.plane_right);
        CHECK(out.panel.top <= in.title_top &&
              out.panel.bottom >= in.footer_top);
        for (const SceneBox &card : out.topics) {
          CHECK(card.bottom >= in.footer_top && card.top <= in.title_bottom);
          CHECK(apart(card, out.panel));
        }
        CHECK(out.lines.cards.size() >= 3u);
        for (const SceneBox &line : out.lines.cards) {
          CHECK(inside(line, out.panel));
          CHECK(apart(line, out.heading) && apart(line, out.help));
          CHECK(!picture || apart(line, out.picture));
          CHECK(!touch || line.height() >= in.finger);
        }
        CHECK(picture == (out.picture.width() > 0.0F));
        CHECK(!picture || inside(out.picture, out.panel));
      }
    }
  }
}

static void the_text_never_looks_like_a_row() {
  for (const bool touch : {false, true}) {
    for (const int rows : {3, 15}) {
      OptionsScreenInput in = plane(853.0F);
      in.touch = touch;
      in.lines = rows;
      in.notes = 4;
      const OptionsScreenLayout out = layout_options_screen(in);
      CHECK(out.notes.size() == 4u && out.lines.cards.size() >= 3u);
      const SceneBox &last = out.lines.cards.back();
      CHECK(last.bottom - out.notes.front().top > 0.5F * in.text);
      CHECK(out.notes.front().height() < 0.7F * last.height());
      CHECK(inside(out.notes.back(), out.panel) &&
            apart(out.notes.back(), out.help));
      CHECK(options_row_plate(out.lines.cards[0], in.text).bottom >
            options_row_plate(out.lines.cards[1], in.text).top);
    }
  }
}

static void the_followed_line_is_shown() {
  OptionsScreenInput in = plane(853.0F);
  for (const int follow : {0, 7, 49, 20}) {
    in.follow = follow;
    const OptionsScreenLayout out = layout_options_screen(in);
    const int shown = static_cast<int>(out.lines.cards.size());
    CHECK(out.lines.first <= follow && follow < out.lines.first + shown);
    CHECK(out.lines.more_above == (out.lines.first > 0));
    CHECK(out.lines.more_below == (out.lines.first + shown < in.lines));
    in.first = out.lines.first;
  }
}

static void a_row_steps_at_its_values_ends() {
  const SceneBox row{0.0F, 0.0F, 300.0F, 30.0F};
  const OptionsRowParts parts = options_row_parts(row, 13.0F);
  CHECK(apart(parts.label, parts.back) && apart(parts.back, parts.value) &&
        apart(parts.value, parts.forward));
  CHECK(inside(options_row_bar(parts), parts.value));
  CHECK(bar_share({10.0F, 0.0F, 110.0F, 5.0F}, 35.0F) == 0.25F);
  CHECK(bar_share({10.0F, 0.0F, 110.0F, 5.0F}, 500.0F) == 1.0F);
}

/* The ring of the game's rows: the page's own two and three for the list. */
static void every_entry_of_a_long_list_is_reached() {
  constexpr int kEntries = 30;
  x2::input::ListWindow list{.before = 2, .slots = 3, .count = kEntries};
  const auto step = [&list](int &row, int by) {
    const int was = row;
    row = (row + by + 5) % 5;
    row = list.stepped(was, row).value_or(row);
    if (list.holds(row)) {
      const int entry = list.entry_of(row);
      row = list.shown(entry, entry, row);
      CHECK(list.entry_of(row) == entry);
    }
  };
  int row = 1;
  for (int entry = 0; entry < kEntries; ++entry) {
    step(row, 1);
    CHECK(list.holds(row) && list.entry_of(row) == entry);
  }
  step(row, 1);
  CHECK(row == 0);
  step(row, -1);
  for (int entry = kEntries - 1; entry >= 0; --entry) {
    CHECK(list.holds(row) && list.entry_of(row) == entry);
    step(row, -1);
  }
  CHECK(row == 1);
}

/* A finger scrolls the list away under the focus. */
static void the_focus_stays_on_its_entry_or_comes_along() {
  x2::input::ListWindow list{.before = 4, .slots = 12, .count = 40};
  int row = list.shown(0, 7, 9);
  CHECK(list.entry_of(row) == 5);
  row = list.shown(4, 13, row);
  CHECK(list.entry_of(row) == 5);
  row = list.shown(20, 29, row);
  CHECK(list.holds(row) && list.entry_of(row) >= 18 &&
        list.entry_of(row) <= 20);
  for (int entry = 20; entry <= 29; ++entry) {
    CHECK(list.holds(list.row_of(entry)));
  }
}

int main() {
  every_entry_of_a_long_list_is_reached();
  the_focus_stays_on_its_entry_or_comes_along();
  parts_stay_apart();
  the_text_never_looks_like_a_row();
  the_followed_line_is_shown();
  a_row_steps_at_its_values_ends();
  std::puts("test_options_screen_layout: passed");
}
