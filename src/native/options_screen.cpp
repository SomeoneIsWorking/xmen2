/*
 * Options (plan #218), drawn from the game's own art by the title label's
 * draw. A row with no node of its own never renders its text box, and a line
 * put there holds glyphs of the game's shared pool until it runs out for every
 * menu (external/xmen2-decomp/docs/notes/menus.md), so every line goes through
 * the title's box, which the game renders and clears each frame.
 *
 * A pointer focuses the row under it; a click steps the end of the value it
 * lands on, a drag or the wheel scrolls, and a press or slide on a volume
 * steps retail's bar to the pointer. The game's own settings are saved a
 * moment after they change: retail saved them only on Accept, and Back lost
 * them.
 */
#include "options_screen.hpp"
#include "kept_state.h"

#include "../input/list_window.hpp"
#include "../input/menu_touch_gaps.hpp"
#include "../input/options_screen_layout.hpp"
#include "../input/touch_runtime.h"
#include "button_look.h"
#include "controller_picture.h"
#include "game_update.hpp"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_modules.h"
#include "menu_item_access.hpp"
#include "menu_item_memory.hpp"
#include "menu_scene.hpp"
#include "menu_text.hpp"
#include "mods_page.hpp"
#include "options_screen_art.hpp"
#include "options_volume_bar.hpp"
#include "pad_glyph_codes.h"
#include "pad_glyphs.h"
#include "port_option_rows.hpp"
#include "prompt_glyph_atlas.h"
#include "retail_menu_model.hpp"
#include "touch_menu_source.hpp"
#include "win32_mouse.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

namespace item = x2::native::menu_item;
namespace menu_scene = x2::native::menu_scene;
namespace menu_text = x2::native::menu_text;
using x2::input::SceneBox;
using x2::native::PortOptionRow;
using x2::native::PortPage;
using x2::native::PortRowKind;
using x2::presentation::ScenePoint;

/* CMenuOptions::onMouse (vtable 0x0069ebd4 +0x80): (x, z, _, message,
   wheel), ret 0x14. */
constexpr std::uint32_t kOnMouse = x2::symbols::xmen2::MenuOptions_OnMouse;
/* CMenuOptions::onBack (+0x24): no arguments, 2 in eax. Retail's discards the
   changes: slot 0x1c of the options object (FUN_0048fed0) puts its options
   block back from the copy taken when the menu opened. */
constexpr std::uint32_t kOnBack = x2::symbols::xmen2::MenuOptions_OnBack;
constexpr std::uint32_t kBackTaken = 2u;
constexpr std::uint32_t kGameOptions = x2::symbols::xmen2::GameOptions_Get;
constexpr std::uint32_t kOptionsBlock = 0x04u;
constexpr std::uint32_t kOptionsKept = 0x22cu;
constexpr std::uint32_t kOptionsBytes = 0x23u;
constexpr std::uint32_t kPointerMove = 0x200u;
constexpr std::uint32_t kButtonDown = 0x201u;
constexpr std::uint32_t kButtonUp = 0x202u;
constexpr std::uint32_t kWheel = x2::native::kWmMouseWheel;

/* The title bar's box gives the sides; heights come from the text labels,
   as a model item's box is not in the scene's z. */
constexpr std::string_view kTitleBar = "title";
constexpr std::string_view kTitle = "label_options";
constexpr std::string_view kFooter = "desctext1";
/* The title's and the footer bar's art past their text, in text heights. */
constexpr float kTitleArt = 1.5F;
constexpr float kFooterArt = 1.0F;
/* A drag scrolls after this share of a row, a slide moves a volume after
   this share of a text height. */
constexpr float kDragStart = 0.4F;
/* Draws the panel takes to open. */
constexpr int kOpenDraws = 9;
/* Draws a changed game setting waits before it is saved, so a held volume
   is written once. */
constexpr int kSaveDraws = 40;
/* A step of a bar is a tenth; it is at the pointer within half a step. A
   step not seen in this many draws is given up. */
constexpr float kHalfStep = 0.05F;
constexpr int kStepDraws = 30;
/* The panel's text from its sides, in text heights. */
constexpr float kTextPad = 0.7F;
/* A row's button in text heights. */
constexpr float kRowGlyph = 1.4F;
/* On touch the text is this much larger than the game's: at the game's size a
   phone's is a millimetre tall. */
constexpr float kTouchText = 1.4F;
static_assert(X2_PICTURE_ASPECT - x2::input::kOptionsPictureAspect < 1e-4F &&
              x2::input::kOptionsPictureAspect - X2_PICTURE_ASPECT < 1e-4F);
/* The gold of the panel's frame, for the headings among its rows; the text's
   colours are packed blue first. */
constexpr std::array<float, 3> kHeading{0.1F, 0.72F, 1.0F};

/* A page's own text, dimmer than its rows. */
constexpr std::array<float, 3> kNote{0.58F, 0.66F, 0.74F};

constexpr std::string_view kDevicesText =
    "A device turns gold while it is used. Start on a new controller during "
    "play asks who plays with it.";

bool on_touch() { return x2::input::touch_runtime_active() != 0; }

float text_scale() { return on_touch() ? kTouchText : 1.0F; }

std::string item_text(x2::guest::GuestCall &call, std::uint32_t self) {
  const std::uint32_t at = call.virtual_call(self, item::kSlotText);
  return at == 0u
             ? std::string()
             : std::string(x2::guest::guest_string(at, menu_text::kLineBytes));
}

/* A page was open when the game was suspended. */
bool g_was_open;
X2_KEEP(g_was_open);

class OptionsScreen {
public:
  bool draw(const CPU &cpu, std::uint32_t self) {
    x2::guest::GuestCall call(cpu);
    const std::uint32_t menu = RD32(self + item::kMenu);
    Screen &screen = screen_for(call, menu);
    if (self != screen.title) {
      return owns(screen, self);
    }
    const auto plane = x2::native::live_scene_plane();
    menu_scene::Vectors vectors;
    if (!plane || !vectors || screen.title_bar == 0u || screen.footer == 0u ||
        screen.rows(PortPage::Hub).empty()) {
      return false;
    }
    const PortPage was_on = screen.page;
    const int was_at = screen.focus;
    track_focus(screen, RD32(menu + x2::menu::kMenuFocus));
    if (was_on == PortPage::Mods && screen.page == PortPage::Mods) {
      if (const auto row = screen.mods.stepped(was_at, screen.focus)) {
        focus_row(cpu, menu, screen, *row);
      }
    }
    if (leave_hidden_row(cpu, menu, screen, was_on, was_at)) {
      track_focus(screen, RD32(menu + x2::menu::kMenuFocus));
    }
    layout(call, screen, *plane);
    if (screen.shown() == PortPage::Mods) {
      show_mods(cpu, menu, screen);
    }
    place_items(screen);
    const float depth = static_cast<float>(
        static_cast<std::int16_t>(RD16(self + item::kDepth)));
    screen.opened = std::min(kOpenDraws, screen.opened + 1);
    const float step =
        static_cast<float>(screen.opened) / static_cast<float>(kOpenDraws);
    const float open = 1.0F - (1.0F - step) * (1.0F - step);
    const Row *focused = screen.focused_row();
    std::vector<SceneBox> plates;
    int selected = -1;
    for (const Row &row : screen.shown_rows()) {
      if (row.box.width() > 0.0F) {
        if (&row == focused) {
          selected = static_cast<int>(plates.size());
        }
        plates.push_back(x2::input::options_row_plate(row.box, screen.text));
      }
    }
    screen.art.show(call, vectors, screen.layout, depth, screen.topic, plates,
                    selected, screen.opened == kOpenDraws ? 1.0F : open);
    write(call, vectors, screen);
    keep_retail_saved(cpu, call, screen);
    for (Row &row : screen.shown_rows()) {
      step_toward_pointer(cpu, row);
    }
    return false;
  }

  void destroy(const CPU &cpu, std::uint32_t self) {
    for (auto at = screens_.begin(); at != screens_.end(); ++at) {
      Screen &screen = at->second;
      if (screen.title != self) {
        continue;
      }
      if (screen.save_in > 0) {
        x2::native::port_option_save_retail(cpu);
      }
      x2::guest::GuestCall call(cpu);
      screen.art.release(call);
      if (press_.menu == at->first) {
        press_ = {};
      }
      screens_.erase(at);
      return;
    }
  }

  /* A page open now is open at once when it is made again. */
  bool put_away(const CPU &cpu) {
    x2::guest::GuestCall call(cpu);
    bool open = false;
    for (auto &[menu, screen] : screens_) {
      if (screen.save_in > 0) {
        x2::native::port_option_save_retail(cpu);
      }
      open = open || screen.opened == kOpenDraws;
      screen.art.release(call);
    }
    screens_.clear();
    press_ = {};
    return open;
  }

  void choose(const CPU &cpu, std::uint32_t menu, const PortOptionRow &option,
              int direction) {
    if (option.kind != PortRowKind::Link) {
      x2::native::port_option_choose(cpu, option, direction);
      return;
    }
    const auto found = screens_.find(menu);
    if (found == screens_.end()) {
      return;
    }
    if (direction < 0) {
      back(cpu, menu);
      return;
    }
    const int player =
        x2::native::port_row_number(option.key, x2::native::kPlayerRowKey);
    if (player > 0) {
      x2::native::port_option_show_seat(static_cast<unsigned>(player - 1));
    }
    if ((option.opens == PortPage::Keys || option.opens == PortPage::Devices) &&
        !x2::native::port_option_value(option).empty()) {
      return; /* No keyboard, so no keys; or no device at all. */
    }
    const std::vector<Row> &rows = found->second.rows(option.opens);
    if (!rows.empty()) {
      focus(cpu, menu, rows.front().item);
    }
  }

  /* Back to the link that opened the page the focus is on; false on a topic,
     where Back is the game's. */
  bool back(const CPU &cpu, std::uint32_t menu) {
    const auto found = screens_.find(menu);
    if (found == screens_.end()) {
      return false;
    }
    track_focus(found->second, RD32(menu + x2::menu::kMenuFocus));
    const Row *link = link_to(found->second, found->second.page);
    if (link == nullptr) {
      return false;
    }
    focus(cpu, menu, link->item);
    return true;
  }

  bool pointer(const CPU &cpu, std::uint32_t menu, ScenePoint point,
               std::uint32_t message, std::int32_t wheel) {
    const auto found = screens_.find(menu);
    if (found == screens_.end() || found->second.opened < kOpenDraws) {
      return false;
    }
    Screen &screen = found->second;
    const Target target = hit(screen, point);
    if (message == kWheel) {
      if (!screen.layout.panel.contains(point)) {
        return false;
      }
      scroll(screen,
             screen.layout.lines.first - wheel / x2::native::kWheelDelta);
      return true;
    }
    if (message == kButtonDown) {
      press_ = {};
      if (target.part == Part::None) {
        return false;
      }
      press_ = {menu, target, Gesture::Tap, point, screen.layout.lines.first};
      if (target.part == Part::Row) {
        Row &row = screen.shown_rows()[target.index];
        focus(cpu, menu, row.item);
        /* A mouse takes hold of a bar at once; a finger may be scrolling. */
        if (row.bar && !on_touch() && grown(*row.bar).contains(point)) {
          press_.gesture = Gesture::Slide;
          aim(row, point);
        }
      }
      return true;
    }
    if (press_.menu == menu && press_.target.part != Part::None) {
      drag(screen, point);
      if (message == kButtonUp) {
        const Press press = press_;
        press_ = {};
        if (press.gesture == Gesture::Tap && target == press.target) {
          tap(cpu, menu, screen, target, point);
        }
      }
      return true;
    }
    if (message == kPointerMove && !on_touch()) {
      /* Crossing the topics on the way elsewhere leaves a player's own pages
         alone. */
      if (target.part == Part::Topic &&
          link_to(screen, screen.page_above()) == nullptr) {
        focus(cpu, menu, screen.rows(PortPage::Hub)[target.index].item);
      } else if (target.part == Part::Row) {
        focus(cpu, menu, screen.shown_rows()[target.index].item);
      }
    }
    return target.part != Part::None;
  }

  /* The bar `self` is drawn in its row, or not at all; nothing for a bar of
     another menu. */
  std::optional<x2::native::VolumeBarPlace> bar(std::uint32_t self) const {
    const auto found = screens_.find(RD32(self + item::kMenu));
    if (found == screens_.end()) {
      return std::nullopt;
    }
    const Screen &screen = found->second;
    for (const Row &row : screen.shown_rows()) {
      const bool borrows = row.option->kind == PortRowKind::Slider &&
                           self == borrowed_bar(screen);
      if (row.value == self || borrows) {
        const auto box = screen.opened == kOpenDraws ? row.bar : std::nullopt;
        return borrows
                   ? x2::native::VolumeBarPlace{box,
                                                x2::native::port_option_level(
                                                    *row.option)}
                   : x2::native::VolumeBarPlace{box, std::nullopt};
      }
    }
    return x2::native::VolumeBarPlace{};
  }

  std::optional<x2::native::OptionsScreenRow> row(std::uint32_t self) const {
    for (const auto &[menu, screen] : screens_) {
      for (const std::vector<Row> &rows : screen.pages) {
        for (const Row &row : rows) {
          if (row.item == self && row.box.width() > 0.0F) {
            return x2::native::OptionsScreenRow{row.touched(), row.bar};
          }
        }
      }
    }
    return std::nullopt;
  }

private:
  struct Row {
    const PortOptionRow *option = nullptr;
    std::uint32_t item = 0u;
    /* A game setting's value item, and its value as last drawn. */
    std::uint32_t value = 0u;
    std::string retail_text;
    SceneBox box;
    /* A topic's share of the gaps beside it, for a pointer. */
    std::optional<SceneBox> reach;
    std::optional<SceneBox> bar;
    const SceneBox &touched() const { return reach ? *reach : box; }
    /* The level a pointer asks a volume for, the level its last step left
       and the draws since. */
    std::optional<float> target;
    float stepped_from = -1.0F;
    int step_draws = 0;
  };

  /* A line of the panel: a row, or the heading over the rows after it. */
  struct Line {
    int row = -1;
    std::string_view heading;
    int mod = -1;
  };

  /* A page's text in lines as wide as the panel's. */
  struct PageText {
    std::string text;
    float width = 0.0F;
    float scale = 0.0F;
    std::vector<std::string> lines;
  };

  struct Screen {
    std::array<std::vector<Row>, x2::native::kPortPages> pages;
    /* Where the focus is: a topic on the hub, or a row of a page; and the
       topic whose card is lit. */
    PortPage page = PortPage::Hub;
    int focus = 0;
    int topic = 0;
    std::vector<Line> lines;
    PageText text_under;
    std::uint32_t title = 0u;
    std::uint32_t title_bar = 0u;
    std::uint32_t footer = 0u;
    x2::native::OptionsScreenArt art;
    x2::input::OptionsScreenLayout layout;
    float text = 0.0F;
    /* Scroll to the focused row until a drag or the wheel moves it. */
    bool follow = true;
    int first = 0;
    x2::input::ListWindow mods;
    int opened = 0;
    /* Draws until a changed game setting is saved. */
    int save_in = 0;

    std::vector<Row> &rows(PortPage which) {
      return pages[static_cast<std::size_t>(which)];
    }
    const std::vector<Row> &rows(PortPage which) const {
      return pages[static_cast<std::size_t>(which)];
    }
    /* The panel's page: a topic previews its own. */
    PortPage shown() const {
      return page == PortPage::Hub
                 ? rows(PortPage::Hub)[static_cast<std::size_t>(topic)]
                       .option->opens
                 : page;
    }
    std::vector<Row> &shown_rows() { return rows(shown()); }
    const std::vector<Row> &shown_rows() const { return rows(shown()); }
    const Row *focused_row() const {
      return page == PortPage::Hub
                 ? nullptr
                 : &rows(page)[static_cast<std::size_t>(focus)];
    }
    /* The page holding the link to the focused one. */
    PortPage page_above() const {
      const Row *link = link_to(*this, page);
      return link == nullptr ? PortPage::Hub : link->option->page;
    }
  };

  enum class Part : std::uint8_t { None, Topic, Heading, Row };
  struct Target {
    Part part = Part::None;
    std::size_t index = 0u;
    bool operator==(const Target &) const = default;
  };
  enum class Gesture : std::uint8_t { Tap, Scroll, Slide };
  struct Press {
    std::uint32_t menu = 0u;
    Target target;
    Gesture gesture = Gesture::Tap;
    ScenePoint start;
    int start_first = 0;
  };

  /* The row that opens `page`; none for the hub. */
  static const Row *link_to(const Screen &screen, PortPage page) {
    if (page == PortPage::Hub) {
      return nullptr;
    }
    for (const std::vector<Row> &rows : screen.pages) {
      for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].option->kind != PortRowKind::Link ||
            rows[i].option->opens != page) {
          continue;
        }
        /* Every player's row opens the one page. */
        return page == PortPage::Seat ? &rows[x2::native::port_option_seat()]
                                      : &rows[i];
      }
    }
    return nullptr;
  }

  Screen &screen_for(x2::guest::GuestCall &call, std::uint32_t menu) {
    const auto found = screens_.find(menu);
    if (found != screens_.end()) {
      return found->second;
    }
    Screen &screen = screens_[menu];
    screen.opened = std::exchange(g_was_open, false) ? kOpenDraws : 0;
    screen.title = item::named(call, menu, kTitle);
    screen.title_bar = item::named(call, menu, kTitleBar);
    screen.footer = item::named(call, menu, kFooter);
    for (std::size_t page = 0; page < x2::native::kPortPages; ++page) {
      for (const PortOptionRow *option :
           x2::native::port_option_rows(static_cast<PortPage>(page))) {
        Row row;
        row.option = option;
        row.item =
            item::named(call, menu, x2::native::port_option_item(*option));
        if (row.item == 0u) {
          continue; /* The install's own Options, without the port's rows. */
        }
        if (option->retail()) {
          row.value = item::named(call, menu, option->retail_value);
        }
        screen.pages[page].push_back(std::move(row));
      }
    }
    menu_scene::Vectors vectors;
    if (vectors) {
      screen.art.load(call, vectors,
                      static_cast<int>(screen.rows(PortPage::Hub).size()));
    }
    return screen;
  }

  static bool owns(const Screen &screen, std::uint32_t self) {
    return std::any_of(screen.pages.begin(), screen.pages.end(),
                       [self](const std::vector<Row> &rows) {
                         return std::any_of(
                             rows.begin(), rows.end(), [self](const Row &row) {
                               return row.item == self || row.value == self;
                             });
                       });
  }

  /* The game's own bar a slider of the port is drawn with: a volume's, which
     is on another page. */
  static std::uint32_t borrowed_bar(const Screen &screen) {
    const std::vector<Row> &rows = screen.rows(PortPage::Audio);
    const auto at = std::ranges::find_if(rows, [](const Row &row) {
      return row.option->kind == PortRowKind::RetailVolume;
    });
    return at == rows.end() ? 0u : at->value;
  }

  static float bar_level(x2::guest::GuestCall &call, const Row &row) {
    return row.option->kind == PortRowKind::Slider
               ? x2::native::port_option_level(*row.option)
               : x2::native::volume_bar_level(call, row.value);
  }

  static void track_focus(Screen &screen, std::uint32_t focused) {
    for (std::size_t page = 0; page < screen.pages.size(); ++page) {
      const std::vector<Row> &rows = screen.pages[page];
      for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].item != focused) {
          continue;
        }
        const auto at = static_cast<PortPage>(page);
        if (at == screen.page && static_cast<int>(i) == screen.focus) {
          return;
        }
        const PortPage before = screen.shown();
        screen.page = at;
        screen.focus = static_cast<int>(i);
        light_topic(screen);
        if (screen.shown() != before) {
          screen.first = 0;
        }
        screen.follow = true;
        return;
      }
    }
  }

  /* A page's rows not shown are its last ones, still in the game's ring. A
     step down onto them goes on to the first row, a step up from the first to
     the last shown; a row whose device left gives the focus to the last one,
     and an empty page to its link. */
  bool leave_hidden_row(const CPU &cpu, std::uint32_t menu,
                        const Screen &screen, PortPage was_on, int was_at) {
    const Row *focused = screen.focused_row();
    if (focused == nullptr || x2::native::port_option_shown(*focused->option)) {
      return false;
    }
    const std::vector<Row> &rows = screen.rows(screen.page);
    const auto shown = std::ranges::count_if(rows, [](const Row &row) {
      return x2::native::port_option_shown(*row.option);
    });
    if (shown == 0) {
      return back(cpu, menu);
    }
    const bool stepped_down =
        was_on == screen.page && was_at != 0 && was_at == screen.focus - 1;
    focus(cpu, menu,
          rows[stepped_down ? 0u : static_cast<std::size_t>(shown) - 1u].item);
    return true;
  }

  static void focus_row(const CPU &cpu, std::uint32_t menu, Screen &screen,
                        int row) {
    screen.focus = row;
    focus(cpu, menu,
          screen.rows(screen.page)[static_cast<std::size_t>(row)].item);
  }

  /* The rows for mods stand for those the panel shows now. */
  static void show_mods(const CPU &cpu, std::uint32_t menu, Screen &screen) {
    const auto shown =
        std::span(screen.lines)
            .subspan(static_cast<std::size_t>(screen.layout.lines.first),
                     screen.layout.lines.cards.size());
    const auto from = std::ranges::find_if(
        shown, [](const Line &line) { return line.mod >= 0; });
    const bool focused = screen.page == PortPage::Mods;
    const int row =
        screen.mods.shown(from == shown.end() ? 0 : from->mod,
                          from == shown.end() ? -1 : shown.back().mod,
                          focused ? screen.focus : -1);
    x2::native::port_option_show_mods(static_cast<unsigned>(screen.mods.first));
    for (Line &line : screen.lines) {
      const int at = line.mod < 0 ? -1 : screen.mods.row_of(line.mod);
      if (line.mod >= 0) {
        line.row = screen.mods.holds(at) ? at : -1;
      }
    }
    if (focused && row != screen.focus) {
      focus_row(cpu, menu, screen, row);
    }
  }

  /* The topic the focus is under. */
  static void light_topic(Screen &screen) {
    if (screen.page == PortPage::Hub) {
      screen.topic = screen.focus;
      return;
    }
    const Row *link = link_to(screen, screen.page);
    while (link != nullptr && link->option->page != PortPage::Hub) {
      link = link_to(screen, link->option->page);
    }
    if (link != nullptr) {
      screen.topic = static_cast<int>(link - screen.rows(PortPage::Hub).data());
    }
  }

  static void layout(x2::guest::GuestCall &call, Screen &screen,
                     const x2::presentation::RetailScenePlane &plane) {
    const SceneBox bar = item::box(screen.title_bar);
    const SceneBox title = item::box(screen.title);
    const SceneBox footer = item::box(screen.footer);
    const float retail =
        menu_text::line_height(call, RD32(screen.title + item::kTextBox));
    screen.text = text_scale() * retail;
    const std::vector<Row> &rows = screen.shown_rows();
    screen.lines.clear();
    int follow = -1;
    std::string_view group;
    x2::input::ListWindow &mods = screen.mods;
    if (screen.shown() == PortPage::Mods) {
      mods.slots = static_cast<int>(x2::native::kModRows);
      mods.before = static_cast<int>(rows.size()) - mods.slots;
      mods.count = static_cast<int>(x2::native::mods_page_count());
      mods.fit();
      for (int i = 0; i < mods.before; ++i) {
        screen.lines.push_back({i, {}});
      }
      for (int i = 0; i < mods.count; ++i) {
        screen.lines.push_back({-1, {}, i});
      }
      if (screen.page == PortPage::Mods) {
        follow = mods.holds(screen.focus)
                     ? mods.before + mods.entry_of(screen.focus)
                     : screen.focus;
      }
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
      if (screen.shown() == PortPage::Mods ||
          !x2::native::port_option_shown(*rows[i].option)) {
        continue;
      }
      const std::string_view heading = rows[i].option->group;
      if (heading != group && !heading.empty()) {
        screen.lines.push_back({-1, heading});
      }
      group = heading;
      if (screen.page != PortPage::Hub && static_cast<int>(i) == screen.focus) {
        follow = static_cast<int>(screen.lines.size());
      }
      screen.lines.push_back({static_cast<int>(i), {}});
    }
    if (screen.shown() == PortPage::Updates) {
      break_text(call, screen, x2::native::game_update_page_text());
    } else if (screen.shown() == PortPage::Mods) {
      break_text(call, screen, x2::native::mods_page_text());
    } else if (screen.shown() == PortPage::Devices) {
      break_text(call, screen, std::string(kDevicesText));
    } else {
      screen.text_under = {};
    }
    /* The heading over a page's first row stays with it. */
    if (follow == 1) {
      follow = 0;
    }
    x2::input::OptionsScreenInput input;
    input.title_left = bar.left;
    input.title_right = bar.right;
    const float title_at = 0.5F * (title.bottom + title.top);
    input.title_top = title_at + (0.5F + kTitleArt) * retail;
    input.title_bottom = title_at - (0.5F + kTitleArt) * retail;
    input.footer_top =
        0.5F * (footer.bottom + footer.top) + (0.5F + kFooterArt) * retail;
    input.plane_left = plane.left();
    input.plane_right = plane.left() + plane.width();
    input.text = screen.text;
    input.finger = x2::input::menu_finger_units(plane);
    input.touch = on_touch();
    input.topics = static_cast<int>(screen.rows(PortPage::Hub).size());
    input.lines = static_cast<int>(screen.lines.size());
    input.most = screen.shown() == PortPage::Mods ? mods.slots : 0;
    input.notes = static_cast<int>(screen.text_under.lines.size());
    input.first = screen.first;
    input.follow = screen.follow ? follow : -1;
    input.picture = screen.shown() == PortPage::Buttons;
    screen.layout = x2::input::layout_options_screen(input);
    screen.first = screen.layout.lines.first;
  }

  /* `text` in the lines it has under the page's rows, a paragraph a line of
     it. */
  static void break_text(x2::guest::GuestCall &call, Screen &screen,
                         std::string text) {
    const SceneBox &panel = screen.layout.heading;
    PageText &under = screen.text_under;
    const float width = panel.width() - 2.0F * kTextPad * screen.text;
    if (!(width > 0.0F)) {
      return; /* The first draw lays the panel out. */
    }
    const float scale = x2::input::kOptionsNoteSize * text_scale();
    if (under.text == text && under.width == width && under.scale == scale) {
      return;
    }
    under = {std::move(text), width, scale, {}};
    const x2::guest::GuestBlock out(menu_text::kLineBytes);
    const std::uint32_t box = RD32(screen.title + item::kTextBox);
    if (!out || box == 0u) {
      return;
    }
    for (std::string_view rest = under.text; !rest.empty();) {
      const std::size_t end = std::min(rest.find('\n'), rest.size());
      menu_text::wrap(call, box, out.address(), rest.substr(0, end), width,
                      under.scale);
      rest.remove_prefix(std::min(end + 1u, rest.size()));
      std::string_view broken =
          x2::guest::guest_string(out.address(), menu_text::kLineBytes);
      while (!broken.empty()) {
        const std::size_t at = std::min(broken.find('\n'), broken.size());
        under.lines.emplace_back(broken.substr(0, at));
        broken.remove_prefix(std::min(at + 1u, broken.size()));
      }
    }
  }

  /* Every item's hit box, which GET /menu and retail read too; a row not
     shown has an empty one. */
  static void place_items(Screen &screen) {
    for (std::vector<Row> &rows : screen.pages) {
      for (Row &row : rows) {
        row.box = {};
        row.bar.reset();
      }
    }
    std::vector<Row> &topics = screen.rows(PortPage::Hub);
    for (std::size_t i = 0;
         i < topics.size() && i < screen.layout.topics.size(); ++i) {
      topics[i].box = screen.layout.topics[i];
      topics[i].reach = screen.layout.topic_reach[i];
    }
    const x2::input::CardStack &shown = screen.layout.lines;
    for (std::size_t i = 0; i < shown.cards.size(); ++i) {
      const Line &line =
          screen.lines[static_cast<std::size_t>(shown.first) + i];
      if (line.row < 0) {
        continue;
      }
      Row &row = screen.shown_rows()[static_cast<std::size_t>(line.row)];
      row.box = shown.cards[i];
      if (row.option->bar()) {
        row.bar = x2::input::options_row_bar(
            x2::input::options_row_parts(row.box, screen.text));
      }
    }
    for (const std::vector<Row> &rows : screen.pages) {
      for (const Row &row : rows) {
        item::set_box(row.item, row.box);
      }
    }
  }

  static std::string label_text(x2::guest::GuestCall &call, const Row &row) {
    /* The game's own rows are in the player's language. */
    return row.option->retail() ? item_text(call, row.item)
                                : x2::native::port_option_label(*row.option);
  }

  static std::string value_text(x2::guest::GuestCall &call, const Row &row) {
    if (row.option->kind == PortRowKind::RetailVolume) {
      return std::to_string(std::lround(
                 100.0F * x2::native::volume_bar_level(call, row.value))) +
             "%";
    }
    if (row.option->retail()) {
      if (row.value == 0u) {
        return {};
      }
      /* Retail's draw refreshes the item's text from its gamevar first. */
      call.thiscall(x2::native::exe_linked(item::kRefresh), row.value);
      return item_text(call, row.value);
    }
    return x2::native::port_option_drawn_value(*row.option);
  }

  /* The way to the shown page: "Controls > Player 1 > Keys". */
  static std::string way(x2::guest::GuestCall &call, const Screen &screen) {
    std::string out;
    for (const Row *link = link_to(screen, screen.shown()); link != nullptr;
         link = link_to(screen, link->option->page)) {
      out.insert(0u, out.empty() ? "" : " > ");
      out.insert(0u, label_text(call, *link));
    }
    return out;
  }

  static void write(x2::guest::GuestCall &call, menu_scene::Vectors &vectors,
                    const Screen &screen) {
    const std::vector<Row> &topics = screen.rows(PortPage::Hub);
    const std::uint32_t style_of = topics.front().item;
    const auto colour = [&](bool lit) {
      return menu_scene::style_color(call, vectors,
                                     RD32(style_of + item::kStyle),
                                     lit ? 1.0F : 0.0F, true, style_of);
    };
    const std::uint32_t lit = colour(true);
    const std::uint32_t plain = colour(false);
    const auto line = [&](const SceneBox &area, const std::string &text,
                          std::uint32_t align, std::uint32_t with) {
      menu_text::fitted_line(call, screen.title, area, text, text_scale(),
                             align | menu_text::kAlignMiddle, with);
    };
    /* Clear of the frame, whose left side is as wide as half a letter. */
    constexpr float kTopicPad = 1.2F;
    for (std::size_t i = 0; i < topics.size(); ++i) {
      line(x2::input::card_text_box(topics[i].box, kTopicPad * screen.text),
           label_text(call, topics[i]), 0u,
           static_cast<int>(i) == screen.topic ? lit : plain);
    }
    if (screen.opened < kOpenDraws) {
      return;
    }
    const auto inset = [&](SceneBox area) {
      area.left += kTextPad * screen.text;
      return area;
    };
    const std::uint32_t gold = menu_scene::pack_color(
        call, vectors.put(3, kHeading[0], kHeading[1], kHeading[2], 1.0F));
    line(inset(screen.layout.heading), way(call, screen), 0u, lit);
    const Row *focused = screen.focused_row();
    const std::vector<Row> &rows = screen.shown_rows();
    const x2::input::CardStack &shown = screen.layout.lines;
    for (std::size_t i = 0; i < shown.cards.size(); ++i) {
      const Line &at = screen.lines[static_cast<std::size_t>(shown.first) + i];
      if (at.row < 0) {
        line(inset(shown.cards[i]), std::string(at.heading), 0u, gold);
        continue;
      }
      const Row &row = rows[static_cast<std::size_t>(at.row)];
      const std::uint32_t with = x2::native::port_option_in_use(*row.option)
                                     ? gold
                                 : &row == focused ? lit
                                                   : plain;
      auto parts = x2::input::options_row_parts(shown.cards[i], screen.text);
      const std::uint8_t glyph = x2::native::port_option_glyph(*row.option);
      if (glyph != 0u) {
        /* A button leaves the rest of its value to the label. */
        parts.label.right = 0.5F * (parts.value.left + parts.value.right) -
                            kRowGlyph * screen.text;
      }
      line(parts.label, label_text(call, row), 0u, with);
      if (glyph != 0u) {
        const x2::native::ButtonMakeScope look(x2::native::port_option_make());
        draw_glyph(call, screen, parts.value, glyph, kRowGlyph * screen.text,
                   with);
      } else if (!row.bar) {
        line(parts.value, value_text(call, row), menu_text::kAlignCentre, with);
      }
      const PortRowKind kind = row.option->kind;
      if (&row == focused &&
          (kind == PortRowKind::Choice || kind == PortRowKind::RetailChoice)) {
        line(parts.back, "<", menu_text::kAlignCentre, with);
        line(parts.forward, ">", menu_text::kAlignCentre, with);
      } else if (kind == PortRowKind::Link) {
        line(parts.forward, ">", menu_text::kAlignCentre, with);
      }
    }
    const std::uint32_t quiet = menu_scene::pack_color(
        call, vectors.put(3, kNote[0], kNote[1], kNote[2], 1.0F));
    const PageText &under = screen.text_under;
    for (std::size_t i = 0;
         i < screen.layout.notes.size() && i < under.lines.size(); ++i) {
      menu_text::fitted_line(call, screen.title, inset(screen.layout.notes[i]),
                             under.lines[i], under.scale,
                             menu_text::kAlignMiddle, quiet);
    }
    const Row &told = focused != nullptr
                          ? *focused
                          : topics[static_cast<std::size_t>(screen.topic)];
    line(inset(screen.layout.help), told.option->help, 0u, plain);
    draw_pad(call, vectors, screen);
  }

  /* One of the font's button glyphs in the middle of `area`, `size` high. */
  static void draw_glyph(x2::guest::GuestCall &call, const Screen &screen,
                         const SceneBox &area, std::uint8_t glyph, float size,
                         std::uint32_t colour) {
    const std::uint32_t box = RD32(screen.title + item::kTextBox);
    const x2::guest::GuestBlock text(menu_text::kLineBytes);
    if (!text || box == 0u || glyph == 0u) {
      return;
    }
    /* A glyph's cell is as wide as it is high. */
    const char name = static_cast<char>(glyph);
    const float natural =
        menu_text::width(call, box, text.address(), {&name, 1u}, 1.0F);
    if (!(natural > 0.0F)) {
      return;
    }
    menu_text::line(call, screen.title, box, area, size / natural,
                    menu_text::kAlignCentre | menu_text::kAlignMiddle, colour,
                    text.address());
  }

  /* The controller with the focused action's button lit. */
  static void draw_pad(x2::guest::GuestCall &call, menu_scene::Vectors &vectors,
                       const Screen &screen) {
    const SceneBox &area = screen.layout.picture;
    if (!(area.width() > 0.0F)) {
      return;
    }
    const Row *focused = screen.focused_row();
    x2::native::controller_picture_light(
        focused != nullptr
            ? x2::native::pad_glyph_code(
                  x2::native::port_option_pad_code(*focused->option))
            : std::uint8_t{0u});
    const x2::native::ButtonMakeScope look(x2::native::port_option_make());
    draw_glyph(
        call, screen, area, static_cast<std::uint8_t>(X2_PAD_GLYPH_GAMEPAD),
        area.width(),
        menu_scene::pack_color(call, vectors.put(3, 1.0F, 1.0F, 1.0F, 1.0F)));
  }

  static void keep_retail_saved(const CPU &cpu, x2::guest::GuestCall &call,
                                Screen &screen) {
    bool changed = false;
    for (Row &row : screen.shown_rows()) {
      if (!row.option->retail()) {
        continue;
      }
      std::string now = value_text(call, row);
      changed = changed || (!row.retail_text.empty() && row.retail_text != now);
      row.retail_text = std::move(now);
    }
    if (changed) {
      screen.save_in = kSaveDraws;
    } else if (screen.save_in > 0 && --screen.save_in == 0) {
      x2::native::port_option_save_retail(cpu);
    }
  }

  static Target hit(const Screen &screen, ScenePoint point) {
    const auto among = [point](const std::vector<Row> &rows, Part part) {
      for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].touched().contains(point)) {
          return Target{part, i};
        }
      }
      return Target{};
    };
    if (const Target topic = among(screen.rows(PortPage::Hub), Part::Topic);
        topic.part != Part::None) {
      return topic;
    }
    if (screen.layout.heading.contains(point) && screen.page != PortPage::Hub) {
      return {Part::Heading, 0u};
    }
    return among(screen.shown_rows(), Part::Row);
  }

  static void scroll(Screen &screen, int first) {
    screen.first = std::max(0, first);
    screen.follow = false;
  }

  static void focus(const CPU &cpu, std::uint32_t menu, std::uint32_t at) {
    if (at != 0u && RD32(menu + x2::menu::kMenuFocus) != at) {
      x2::guest::GuestCall call(cpu);
      item::focus(call, menu, at);
    }
  }

  static SceneBox grown(const SceneBox &bar) {
    return {bar.left - bar.height(), bar.bottom - bar.height(),
            bar.right + bar.height(), bar.top + bar.height()};
  }

  static void aim(Row &row, ScenePoint point) {
    if (!row.target) {
      row.stepped_from = -1.0F;
    }
    row.target = x2::input::bar_share(*row.bar, point.x);
  }

  void drag(Screen &screen, ScenePoint point) {
    if (press_.target.part != Part::Row ||
        press_.target.index >= screen.shown_rows().size()) {
      return;
    }
    Row &row = screen.shown_rows()[press_.target.index];
    const float dx = point.x - press_.start.x;
    const float dz = point.z - press_.start.z;
    if (press_.gesture == Gesture::Tap) {
      if (std::fabs(dz) > kDragStart * screen.layout.lines.pitch &&
          std::fabs(dz) >= std::fabs(dx)) {
        press_.gesture = Gesture::Scroll;
      } else if (row.bar && std::fabs(dx) > kDragStart * screen.text) {
        press_.gesture = Gesture::Slide;
      }
    }
    if (press_.gesture == Gesture::Scroll) {
      scroll(screen, x2::input::cards_scrolled(screen.layout.lines,
                                               press_.start_first, dz));
    } else if (press_.gesture == Gesture::Slide && row.bar) {
      aim(row, point);
    }
  }

  void tap(const CPU &cpu, std::uint32_t menu, Screen &screen, Target target,
           ScenePoint point) {
    if (target.part == Part::Heading) {
      back(cpu, menu);
      return;
    }
    if (target.part == Part::Topic) {
      choose(cpu, menu, *screen.rows(PortPage::Hub)[target.index].option, 1);
      return;
    }
    Row &row = screen.shown_rows()[target.index];
    if (row.bar) {
      if (point.x >= row.bar->left - row.bar->height()) {
        aim(row, point);
      }
      return;
    }
    const auto parts = x2::input::options_row_parts(row.box, screen.text);
    const bool steps_back = (row.option->kind == PortRowKind::Choice ||
                             row.option->kind == PortRowKind::RetailChoice) &&
                            parts.back.contains(point);
    choose(cpu, menu, *row.option, steps_back ? -1 : 1);
  }

  /* One step toward the level the pointer asks for, once the last
     one has moved it. */
  void step_toward_pointer(const CPU &cpu, Row &row) const {
    if (!row.target) {
      return;
    }
    x2::guest::GuestCall call(cpu);
    const float level = bar_level(call, row);
    const bool held = press_.menu != 0u && press_.gesture == Gesture::Slide;
    if (std::fabs(*row.target - level) <= kHalfStep) {
      if (!held) {
        row.target.reset();
      }
      return;
    }
    if (level == row.stepped_from && ++row.step_draws < kStepDraws) {
      return;
    }
    if (level == row.stepped_from && !held) {
      row.target.reset();
      return;
    }
    row.stepped_from = level;
    row.step_draws = 0;
    x2::native::port_option_choose(cpu, *row.option,
                                   *row.target > level ? 1 : -1);
  }

  std::unordered_map<std::uint32_t, Screen> screens_;
  Press press_;
};

OptionsScreen g_screen;
X2_PUT_AWAY([](const CPU &cpu) { g_was_open = g_screen.put_away(cpu); });

/* A row to choose at the next draw, and which way. */
std::atomic<const PortOptionRow *> g_asked{nullptr};
std::atomic<int> g_asked_direction{1};

bool is_options(std::uint32_t menu) {
  return x2::menu::classify_menu(RD32(menu), x2::native::guest_exe_base()) ==
         std::string_view("CMenuOptions");
}

} // namespace

void x2::native::options_screen_choose(const CPU &cpu, std::uint32_t menu,
                                       const PortOptionRow &row,
                                       int direction) {
  g_screen.choose(cpu, menu, row, direction);
}

void x2::native::options_screen_ask(const PortOptionRow &row, int direction) {
  g_asked_direction = direction;
  g_asked = &row;
}

bool x2::native::options_screen_draw(const CPU &cpu, std::uint32_t self) {
  const std::uint32_t menu = RD32(self + item::kMenu);
  if (!is_options(menu)) {
    return false;
  }
  const bool drawn = g_screen.draw(cpu, self);
  if (const PortOptionRow *asked = g_asked.exchange(nullptr)) {
    g_screen.choose(cpu, menu, *asked, g_asked_direction);
  }
  return drawn;
}

void x2::native::options_screen_destroy(const CPU &cpu, std::uint32_t self) {
  g_screen.destroy(cpu, self);
}

bool x2::native::options_screen_has_row(std::string_view menu_class,
                                        std::string_view name) {
  if (menu_class != "CMenuOptions") {
    return false;
  }
  const PortOptionRow *row = port_option_row(name);
  return port_option_row_of_item(name) != nullptr ||
         (row != nullptr && row->retail());
}

std::optional<x2::native::OptionsScreenRow>
x2::native::options_screen_row(std::uint32_t item) {
  return g_screen.row(item);
}

std::optional<x2::native::VolumeBarPlace>
x2::native::options_screen_bar(std::uint32_t self) {
  return g_screen.bar(self);
}

extern "C" void x2_override_005cb5f0(CPU *cpu) {
  const std::uint32_t esp = cpu->reg[kX86pEsp];
  const ScenePoint point{
      static_cast<float>(static_cast<std::int32_t>(RD32(esp + 4u))),
      static_cast<float>(static_cast<std::int32_t>(RD32(esp + 8u)))};
  if (g_screen.pointer(*cpu, cpu->reg[kX86pEcx], point, RD32(esp + 16u),
                       static_cast<std::int32_t>(RD32(esp + 20u)))) {
    cpu->reg[kX86pEax] &= ~0xffu;
    cpu->reg[kX86pEsp] += 4u + 20u;
    return;
  }
  x86_guest_body(cpu, "XMen2.exe", kOnMouse);
}

/* A setting takes effect as it is changed, so what retail would go back to is
   what is set now. */
static void keep_game_options(const CPU &cpu) {
  const std::uint32_t options = x2::guest::GuestCall(cpu).cdecl_call(
      x2::native::exe_linked(kGameOptions));
  for (std::uint32_t i = 0; i < kOptionsBytes; ++i) {
    WR8(options + kOptionsKept + i, RD8(options + kOptionsBlock + i));
  }
}

extern "C" void x2_override_005cbc00(CPU *cpu) {
  if (g_screen.back(*cpu, cpu->reg[kX86pEcx])) {
    cpu->reg[kX86pEax] = kBackTaken;
    cpu->reg[kX86pEsp] += 4u;
    return;
  }
  keep_game_options(*cpu);
  x86_guest_body(cpu, "XMen2.exe", kOnBack);
}

__attribute__((constructor)) static void x2_options_screen_register(void) {
  x86_register_override("XMen2.exe", kOnBack, x2_override_005cbc00);
  x86_register_override("XMen2.exe", kOnMouse, x2_override_005cb5f0);
}
