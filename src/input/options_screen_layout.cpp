#include "options_screen_layout.hpp"

#include <algorithm>
#include <cmath>

namespace x2::input {
namespace {

/* The gap under the title and over the footer bar, in text heights, and
   between the cards and the panel. */
constexpr float kEdgeGap = 0.6F;
constexpr float kPanelGap = 1.2F;
/* The cards keep the PDA row's proportions and pitch. */
constexpr float kCardAspect = 5.0F;
constexpr float kCardPitch = 1.12F;
/* The panel's frame, which rows stay inside, and the help line's height, in
   text heights. */
constexpr float kFrame = 1.1F;
constexpr float kHelpHeight = 2.0F;
/* A row in text heights with a mouse or pad; a finger on touch. */
constexpr float kRowHeight = 2.4F;
/* The gap between two rows' plates, a line of the page's text, the space over
   the first one, and the most of the lines' place the text takes. */
constexpr float kPlateGap = 0.3F;
constexpr float kNoteHeight = 1.5F;
constexpr float kNoteGap = 0.9F;
constexpr float kNoteShare = 0.5F;
/* The value's share of a row, the text's inset from its ends and an arrow's
   width, in text heights. */
constexpr float kValueShare = 0.46F;
constexpr float kInset = 1.1F;
constexpr float kArrow = 1.6F;
/* The controller's share of a wide panel, whose rows then hold only a button
   beside their label, and how much of its height a panel is wide at least to
   hold it at the side. */
constexpr float kPictureShare = 0.52F;
constexpr float kWidePanel = 0.8F;
/* The most of a narrow panel's lines the controller takes. */
constexpr float kPictureTop = 0.42F;
/* A volume's bar in text heights. */
constexpr float kBarHeight = 0.62F;

CardStack rows_in(const SceneBox &area, float pitch, int entries, int most,
                  int first) {
  CardStack out;
  out.pitch = pitch;
  out.entries = std::max(0, entries);
  out.rows = std::max(1, static_cast<int>(std::floor(area.height() / pitch)));
  if (most > 0) {
    out.rows = std::min(out.rows, most);
  }
  out.first = std::clamp(first, 0, std::max(0, out.entries - out.rows));
  const int shown = std::min(out.rows, out.entries - out.first);
  for (int i = 0; i < shown; ++i) {
    const float top = area.top - static_cast<float>(i) * pitch;
    out.cards.push_back({area.left, top - pitch, area.right, top});
  }
  out.more_above = out.first > 0;
  out.more_below = out.first + shown < out.entries;
  return out;
}

} // namespace

OptionsScreenLayout layout_options_screen(const OptionsScreenInput &input) {
  OptionsScreenLayout out;
  if (!(input.text > 0.0F) || input.topics < 1) {
    return out;
  }
  const float top = input.title_bottom - kEdgeGap * input.text;
  const float bottom = input.footer_top + kEdgeGap * input.text;
  const float margin = std::max(0.0F, input.title_left - input.plane_left);
  const float width = input.title_right - input.title_left;
  const auto count = static_cast<float>(input.topics);
  const float fitting = (top - bottom) / (count - 1.0F + 1.0F / kCardPitch);
  const float step = std::min(std::max(kCardPitch * width / kCardAspect,
                                       input.touch ? input.finger : 0.0F),
                              fitting);
  for (int i = 0; i < input.topics; ++i) {
    const float at = top - static_cast<float>(i) * step;
    out.topics.push_back(
        {input.title_left, at - step / kCardPitch, input.title_right, at});
    const float gap = 0.5F * (step - step / kCardPitch);
    SceneBox reach = out.topics.back();
    reach.bottom -= gap;
    reach.top += gap;
    out.topic_reach.push_back(reach);
  }
  const float left = input.title_right + kPanelGap * input.text;
  out.panel = {left, bottom, std::max(left, input.plane_right - margin),
               input.title_top};
  const float frame = kFrame * input.text;
  const SceneBox inner{out.panel.left + frame, out.panel.bottom + frame,
                       out.panel.right - frame, out.panel.top - frame};
  const float help = kHelpHeight * input.text;
  out.heading = {inner.left, inner.top - help, inner.right, inner.top};
  out.help = {inner.left, inner.bottom, inner.right, inner.bottom + help};
  SceneBox area{inner.left, out.help.top, inner.right, out.heading.bottom};
  if (input.picture) {
    if (out.panel.width() > kWidePanel * out.panel.height()) {
      const float wide = std::min(kPictureShare * area.width(),
                                  area.height() / kOptionsPictureAspect);
      const float tall = kOptionsPictureAspect * wide;
      const float middle = 0.5F * (area.bottom + area.top);
      out.picture = {area.right - wide, middle - 0.5F * tall, area.right,
                     middle + 0.5F * tall};
      area.right -= wide + input.text;
    } else {
      const float tall = std::min(kOptionsPictureAspect * area.width(),
                                  kPictureTop * area.height());
      const float half = 0.5F * tall / kOptionsPictureAspect;
      const float middle = 0.5F * (area.left + area.right);
      out.picture = {middle - half, area.top - tall, middle + half, area.top};
      area.top -= tall + 0.5F * input.text;
    }
  }
  float pitch = kRowHeight * input.text;
  if (input.touch) {
    pitch = std::max(pitch, input.finger);
  }
  const float note = kNoteHeight * input.text;
  const float over = kNoteGap * input.text;
  const int notes = std::min(
      input.notes,
      static_cast<int>(std::floor((kNoteShare * area.height() - over) / note)));
  if (notes > 0) {
    area.bottom += over + static_cast<float>(notes) * note;
  }
  pitch = std::min(pitch, area.height());
  out.lines = rows_in(area, pitch, input.lines, input.most, input.first);
  if (input.follow >= 0) {
    int first = out.lines.first;
    first = std::max(first, input.follow - out.lines.rows + 1);
    first = std::min(first, input.follow);
    if (first != out.lines.first) {
      out.lines = rows_in(area, pitch, input.lines, input.most, first);
    }
  }
  const float last =
      out.lines.cards.empty() ? area.top : out.lines.cards.back().bottom;
  for (int i = 0; i < notes; ++i) {
    const float at = last - over - static_cast<float>(i) * note;
    out.notes.push_back({area.left, at - note, area.right, at});
  }
  const float middle = 0.5F * (area.left + area.right);
  const float half = 0.5F * input.text;
  out.more_above = {middle - input.text, area.top, middle + input.text,
                    area.top + half};
  const float end = area.top - static_cast<float>(out.lines.rows) * pitch;
  out.more_below = {middle - input.text, end - half, middle + input.text, end};
  return out;
}

SceneBox options_row_plate(const SceneBox &row, float text) {
  const float half = 0.5F * kPlateGap * text;
  return {row.left, row.bottom + half, row.right, row.top - half};
}

OptionsRowParts options_row_parts(const SceneBox &row, float text) {
  const float inset = kInset * text;
  const float split = row.right - kValueShare * row.width();
  OptionsRowParts out;
  out.label = {row.left + inset, row.bottom, split - inset, row.top};
  const SceneBox end{split, row.bottom, row.right - inset, row.top};
  const float arrow = std::min(kArrow * text, 0.25F * end.width());
  out.back = {end.left, end.bottom, end.left + arrow, end.top};
  out.forward = {end.right - arrow, end.bottom, end.right, end.top};
  out.value = {out.back.right, end.bottom, out.forward.left, end.top};
  return out;
}

SceneBox options_row_bar(const OptionsRowParts &parts) {
  const float middle = 0.5F * (parts.value.bottom + parts.value.top);
  /* A text height back out of the arrow's width. */
  const float text = parts.back.width() / kArrow;
  const float half = 0.5F * kBarHeight * text;
  return {parts.value.left, middle - half, parts.value.right, middle + half};
}

float bar_share(const SceneBox &bar, float x) {
  if (!(bar.width() > 0.0F)) {
    return 0.0F;
  }
  return std::clamp((x - bar.left) / bar.width(), 0.0F, 1.0F);
}

} // namespace x2::input
