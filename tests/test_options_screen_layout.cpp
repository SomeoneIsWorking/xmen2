/* Where Options puts its parts, at the shapes of window it is shown in. */
#include "options_screen_layout.hpp"
#include "pad_picture_layout.hpp"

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

static void one_button_of_the_pad_is_lit() {
  const SceneBox area{0.0F, 0.0F, 144.0F, 144.0F * kPadPictureAspect};
  /* Every code an action can have, a stick's directions on their stick. */
  for (std::uint32_t code = 1u; code <= 0x1eu; ++code) {
    if (code > 10u && code < 0x11u) {
      continue;
    }
    const auto parts = layout_pad_picture(area, code);
    int lit = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
      CHECK(inside(parts[i].box, area));
      lit += parts[i].lit ? 1 : 0;
      CHECK(!parts[i].lit || parts[i].code == code);
      for (std::size_t j = 0; j < i; ++j) {
        CHECK(apart(parts[i].box, parts[j].box));
      }
    }
    CHECK(lit == 1);
  }
  const SceneBox body = pad_picture_body(area);
  CHECK(body.width() == body.height() && body.left == area.left);
  for (const PadPicturePart &part : layout_pad_picture(area, 0u)) {
    CHECK(!part.lit);
  }
}

int main() {
  parts_stay_apart();
  the_followed_line_is_shown();
  a_row_steps_at_its_values_ends();
  one_button_of_the_pad_is_lit();
  std::puts("test_options_screen_layout: passed");
}
