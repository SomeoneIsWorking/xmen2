#include "options_menu_derived.hpp"

#include "options_menu.h"
#include "options_screen_art.hpp"
#include "port_option_catalog.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <string_view>
#include <vector>

namespace x2::native {
namespace {

constexpr std::string_view kTitle = "label_options";
constexpr std::string_view kNoStack = "no_stack";
constexpr std::string_view kStartActive = "startactive";
/* The items CMenuItemManager holds. */
constexpr std::size_t kItemCap = 175u;
/* What stays of Options. Its settings' panel, Accept and the controller page
   are dropped; an item that is not in the file draws
   nothing. */
constexpr std::array<std::string_view, 15> kKept{"track01",
                                                 "track02",
                                                 "helpbar",
                                                 "helpbar_hinge_left",
                                                 "helpbar_hinge_right",
                                                 "desctext1",
                                                 "desctext2",
                                                 "desctext3",
                                                 "desctext4",
                                                 "desctext5",
                                                 "title_bracket_top",
                                                 "title",
                                                 "title_light",
                                                 "title_focus",
                                                 "label_options"};

const xmlb::Node *named(const xmlb::Node &root, std::string_view name) {
  for (const xmlb::Node &child : root.children) {
    if (child.name == "item" && child.get("name") == name) {
      return &child;
    }
  }
  return nullptr;
}

std::string_view prompt(const PortOptionRow &row) {
  switch (row.kind) {
  case PortRowKind::Link:
    return "$MENU_ACCEPT Open";
  case PortRowKind::Action:
    return row.page == PortPage::Updates || row.page == PortPage::Mods
               ? "$MENU_ACCEPT Choose"
               : "$MENU_ACCEPT Restore";
  case PortRowKind::Binding:
    return row.page == PortPage::Seat ? "$MENU_ACCEPT Choose"
                                      : "$MENU_ACCEPT Bind";
  default:
    return "$MENU_ACCEPT Change";
  }
}

xmlb::Node port_item(const PortOptionRow &row) {
  xmlb::Node item{"item", {}, {}};
  item.set("animtext_scene", "options");
  item.set("leftcmd", port_option_command(-1));
  item.set("name", port_option_item(row));
  item.set("rightcmd", port_option_command(1));
  item.set("style", "STYLE_MENU_WHITE_MED");
  item.set("text", row.label);
  item.set("textalignx", "TEXT_ALIGN_LEFT");
  item.set("usecmd", port_option_command(1));
  return item;
}

/* The game's own label item without the focus art of the panel it left. A
   choice's row goes round either way. */
std::optional<xmlb::Node> game_item(const xmlb::Node &retail,
                                    const PortOptionRow &row) {
  const xmlb::Node *label = named(retail, row.key);
  if (label == nullptr) {
    return std::nullopt;
  }
  xmlb::Node item = *label;
  item.children.clear();
  std::erase_if(item.attrs,
                [](const auto &attr) { return attr.first == kStartActive; });
  if (const auto use = item.get("usecmd")) {
    const std::string command(*use);
    item.set("leftcmd", command);
    item.set("rightcmd", command);
  }
  return item;
}

/* `page`'s rows in a ring of their own, then their values, added to
   `root`; false when the game's file lacks one of their items. */
bool add_page(const xmlb::Node &retail, PortPage page, xmlb::Node *root) {
  std::vector<xmlb::Node> ring;
  std::vector<xmlb::Node> values;
  for (const PortOptionRow *row : port_option_rows(page)) {
    std::optional<xmlb::Node> item =
        row->retail() ? game_item(retail, *row) : port_item(*row);
    const xmlb::Node *value =
        row->retail() ? named(retail, row->retail_value) : nullptr;
    if (!item || (row->retail() && value == nullptr)) {
      return false;
    }
    item->set("desctext2", std::string(prompt(*row)));
    ring.push_back(std::move(*item));
    if (value != nullptr) {
      values.push_back(*value);
    }
  }
  const std::size_t count = ring.size();
  for (std::size_t i = 0; i < count; ++i) {
    const auto name = [&](std::size_t at) {
      return std::string(*ring[at % count].get("name"));
    };
    const std::string down = name(i + 1u);
    const std::string up = name(i + count - 1u);
    ring[i].set("down", down);
    ring[i].set("up", up);
  }
  if (page == PortPage::Hub && !ring.empty()) {
    ring.front().set(std::string(kStartActive), "true");
  }
  for (std::vector<xmlb::Node> *items : {&ring, &values}) {
    std::move(items->begin(), items->end(), std::back_inserter(root->children));
  }
  return true;
}

} // namespace

std::optional<xmlb::Node> derive_options_menu(const xmlb::Node &retail,
                                              std::string *why) {
  if (retail.name != "MENU" || retail.get("type") != "OPTIONS_MENU" ||
      named(retail, kTitle) == nullptr) {
    *why = "not the Options menu";
    return std::nullopt;
  }
  xmlb::Node root = retail;
  std::erase_if(root.children, [](const xmlb::Node &child) {
    if (child.name != "item") {
      return false;
    }
    const auto name = child.get("name");
    return !name || std::find(kKept.begin(), kKept.end(), *name) == kKept.end();
  });
  std::erase_if(root.attrs,
                [](const auto &attr) { return attr.first == kNoStack; });
  for (std::size_t page = 0; page < kPortPages; ++page) {
    if (!add_page(retail, static_cast<PortPage>(page), &root)) {
      *why = "one of the game's own settings is missing";
      return std::nullopt;
    }
  }
  if (root.children.size() > kItemCap) {
    *why = "more items than a menu holds";
    return std::nullopt;
  }
  return root;
}

std::optional<xmlb::Node> derive_options_package(const xmlb::Node &retail,
                                                 std::string *why) {
  if (retail.name != "packagedef") {
    *why = "not a package";
    return std::nullopt;
  }
  xmlb::Node root = retail;
  std::vector<xmlb::Node> models;
  for (const std::string_view model : options_screen_models()) {
    xmlb::Node node{"model", {}, {}};
    node.set("filename", std::string(model));
    models.push_back(std::move(node));
  }
  root.children.insert(root.children.begin(),
                       std::make_move_iterator(models.begin()),
                       std::make_move_iterator(models.end()));
  return root;
}

} // namespace x2::native
