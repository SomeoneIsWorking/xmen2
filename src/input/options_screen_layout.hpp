#ifndef X2_OPTIONS_SCREEN_LAYOUT_HPP
#define X2_OPTIONS_SCREEN_LAYOUT_HPP

#include "touch_cards.hpp"

#include <vector>

/* Where Options (plan #218) puts its parts over the footer bar: a column of
   hinged topic cards under the title, and beside both one panel holding the
   shown page: a heading, its lines and a line of help at the foot. The
   buttons' page also shows a controller, beside the lines where the panel is
   wide and over them where it is not. Scene units, z up. */
namespace x2::input {

/* The controller picture's height over its width. */
inline constexpr float kOptionsPictureAspect = 704.0F / 960.0F;
/* The size of a page's text beside its rows'. */
inline constexpr float kOptionsNoteSize = 0.85F;

struct OptionsScreenInput {
  /* The title bar's sides, the top and bottom of its art and the top of the
     footer bar's. */
  float title_left = 0.0F;
  float title_right = 0.0F;
  float title_top = 0.0F;
  float title_bottom = 0.0F;
  float footer_top = 0.0F;
  /* The plane's sides; the panel keeps the title's margin from the right. */
  float plane_left = 0.0F;
  float plane_right = 0.0F;
  /* A row's text height and a finger. */
  float text = 0.0F;
  float finger = 0.0F;
  bool touch = false;
  int topics = 0;
  /* The page's lines, headings among its rows. */
  int lines = 0;
  /* The most of them shown at once; 0 for as many as fit. */
  int most = 0;
  /* The lines of the text that explains the page. */
  int notes = 0;
  int first = 0;
  /* The line to keep shown, or -1. */
  int follow = -1;
  bool picture = false;
};

struct OptionsScreenLayout {
  std::vector<SceneBox> topics;
  /* What a pointer takes for each topic: its card and half of each gap. */
  std::vector<SceneBox> topic_reach;
  SceneBox panel;
  SceneBox heading;
  /* The lines shown from `lines.first`, inside the panel. */
  CardStack lines;
  /* The page's text, set apart under its rows. */
  std::vector<SceneBox> notes;
  SceneBox help;
  /* The controller; empty without one. */
  SceneBox picture;
  /* The arrows that say there is more above and below. */
  SceneBox more_above;
  SceneBox more_below;
};

OptionsScreenLayout layout_options_screen(const OptionsScreenInput &input);

/* The plate of the row at `row`, which touches the next row's; plates leave a
   gap between them. */
SceneBox options_row_plate(const SceneBox &row, float text);

/* The parts of a row: its label, its value, and the ends of the value that
   step it back and forward. */
struct OptionsRowParts {
  SceneBox label;
  SceneBox value;
  SceneBox back;
  SceneBox forward;
};
OptionsRowParts options_row_parts(const SceneBox &row, float text);

/* A volume's bar in its row's value. */
SceneBox options_row_bar(const OptionsRowParts &parts);
/* The share of `bar` from its left at `x`, 0 to 1. */
float bar_share(const SceneBox &bar, float x);

} // namespace x2::input

#endif
