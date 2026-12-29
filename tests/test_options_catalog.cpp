/* Options' rows and the menu derived from them: every key the game has is on
   offer once, and every page is a closed ring inside a menu the game can
   hold. */
#include "binding_rows.h"
#include "game_update.hpp"
#include "mods_page.hpp"
#include "options_menu.h"
#include "options_menu_derived.hpp"
#include "options_screen_art.hpp"
#include "pad_binding_rows.hpp"
#include "port_option_catalog.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

using namespace x2::native;

static bool g_host_is_display;
namespace x2::presentation {
bool host_window_fills_display() { return g_host_is_display; }
} // namespace x2::presentation
namespace x2::native {
static bool g_updates = true;
bool game_update_offered() { return g_updates; }
bool mods_offered() { return true; }
std::string port_option_command(int direction) {
  return direction < 0 ? "prev" : "next";
}
std::span<const std::string_view> options_screen_models() {
  static const std::string_view models[] = {"ui/models/one", "ui/models/two"};
  return models;
}
} // namespace x2::native

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

static xmlb::Node item(std::string_view name) {
  xmlb::Node node{"item", {}, {}};
  node.set("name", std::string(name));
  node.set("usecmd", "setincrement x");
  return node;
}

/* The items of the retail file the derivation reads, and two it drops. */
static xmlb::Node retail_options() {
  xmlb::Node root{"MENU", {}, {}};
  root.set("type", "OPTIONS_MENU");
  for (const char *name : {"track01",
                           "title",
                           "label_options",
                           "desctext1",
                           "label_accept",
                           "label_controller",
                           "label_effects_volume",
                           "fx_vol",
                           "label_music_volume",
                           "music_vol",
                           "label_combat_music",
                           "combat_music",
                           "label_subtitles",
                           "subtitles",
                           "label_view_angle",
                           "view_angle",
                           "label_view_cycle",
                           "view_cycle",
                           "label_view_follow",
                           "view_follow",
                           "label_view_shake",
                           "view_shake",
                           "label_vibration",
                           "vibration"}) {
    root.children.push_back(item(name));
  }
  return root;
}

static void every_key_is_offered_once() {
  std::multiset<int> rows;
  for (const PortOptionRow *row : port_option_rows(PortPage::Keys)) {
    if (row->kind == PortRowKind::Binding) {
      rows.insert(port_row_number(row->key, kKeyBindingRowKey));
      CHECK(!row->group.empty());
    }
  }
  CHECK(rows.size() == x2::input::INPUT_BINDING_ROWS);
  for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
    CHECK(rows.count(i) == 1u);
  }
}

/* What a direction chooses stays put: a player's buttons are the actions
   without one, named without the power their console button casts. */
static void buttons_have_no_directions() {
  std::multiset<int> rows;
  for (const PortOptionRow *row : port_option_rows(PortPage::Buttons)) {
    const int n = port_row_number(row->key, kPadBindingRowKey);
    if (n >= 0) {
      rows.insert(n);
      CHECK(row->label.find('/') == std::string::npos || n > 7);
    }
  }
  CHECK((rows == std::multiset<int>{4, 5, 6, 7, 8, 9, 10, 11, 16, 17, 18}));
}

static void window_mode_needs_a_window() {
  const auto offered = [] {
    for (const PortOptionRow *row : port_option_rows(PortPage::Video)) {
      if (row->key == "window_mode") {
        return true;
      }
    }
    return false;
  };
  CHECK(offered());
  g_host_is_display = true;
  CHECK(!offered());
  g_host_is_display = false;
}

/* Where a launcher brings new versions there is neither the page nor a way to
   it. */
static void updates_can_be_left_out() {
  const auto topics = port_option_rows(PortPage::Hub).size();
  CHECK(port_option_rows(PortPage::Updates).size() == 2u);
  g_updates = false;
  CHECK(port_option_rows(PortPage::Updates).empty());
  CHECK(port_option_rows(PortPage::Hub).size() == topics - 1u);
  std::string why;
  const auto menu = derive_options_menu(retail_options(), &why);
  CHECK(menu);
  for (const xmlb::Node &child : menu->children) {
    CHECK(child.get("name")->find("update") == std::string::npos);
  }
  g_updates = true;
}

static void every_page_is_a_ring() {
  std::string why;
  const auto menu = derive_options_menu(retail_options(), &why);
  CHECK(menu);
  CHECK(menu->children.size() < 175u);
  std::map<std::string, const xmlb::Node *> items;
  int active = 0;
  for (const xmlb::Node &child : menu->children) {
    CHECK(items.emplace(std::string(*child.get("name")), &child).second);
    active += child.get("startactive") ? 1 : 0;
  }
  CHECK(active == 1);
  CHECK(items.count("track01") == 1u && items.count("label_accept") == 0u &&
        items.count("label_controller") == 0u);
  for (std::size_t page = 0; page < kPortPages; ++page) {
    const auto rows = port_option_rows(static_cast<PortPage>(page));
    CHECK(!rows.empty());
    std::string at = port_option_item(*rows.front());
    for (const PortOptionRow *row : rows) {
      CHECK(at == port_option_item(*row));
      const std::string down(*items.at(at)->get("down"));
      CHECK(items.at(down)->get("up") == at);
      at = down;
    }
    CHECK(at == port_option_item(*rows.front()));
  }
  /* A game's choice goes round either way; the port's rows step both. */
  CHECK(items.at("label_subtitles")->get("leftcmd") == "setincrement x");
  CHECK(items.at("port_option_shadows")->get("leftcmd") == "prev");
  CHECK(items.at("port_option_shadows")->get("usecmd") == "next");
}

static void another_menu_is_refused() {
  std::string why;
  xmlb::Node other = retail_options();
  other.set("type", "MAIN_MENU");
  CHECK(!derive_options_menu(other, &why) && !why.empty());
  xmlb::Node short_of_one = retail_options();
  short_of_one.children.pop_back();
  why.clear();
  CHECK(!derive_options_menu(short_of_one, &why) && !why.empty());
}

static void the_package_gains_the_art() {
  std::string why;
  xmlb::Node package{"packagedef", {}, {}};
  package.children.push_back({"model", {}, {}});
  const auto out = derive_options_package(package, &why);
  CHECK(out && out->children.size() == 3u);
  CHECK(out->children[0].get("filename") == "ui/models/one");
}

int main() {
  every_key_is_offered_once();
  buttons_have_no_directions();
  window_mode_needs_a_window();
  every_page_is_a_ring();
  updates_can_be_left_out();
  another_menu_is_refused();
  the_package_gains_the_art();
  std::puts("test_options_catalog: passed");
}
