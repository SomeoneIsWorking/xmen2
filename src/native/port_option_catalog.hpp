#ifndef X2_PORT_OPTION_CATALOG_HPP
#define X2_PORT_OPTION_CATALOG_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

/* The game's Options as the port organises it (plan #218): topics, the page
   each opens, and every row those pages hold, the game's own settings and
   the port's alike. The one place a setting is given a page; the derived
   menu, its drawing, its commands and GET /menu all read it. */
namespace x2::native {

enum class PortPage {
  /* The topics themselves. */
  Hub,
  Audio,
  Video,
  Camera,
  Hud,
  Controls,
  Gameplay,
  /* Mods of the 2005 game (mods_page.hpp). */
  Mods,
  /* New versions of the port (game_update.hpp). */
  Updates,
  /* Every keyboard and controller, and the player it plays for. */
  Devices,
  /* One player's devices, and that player's keys and buttons. */
  Seat,
  Keys,
  Buttons
};
inline constexpr std::size_t kPortPages = 13u;

enum class PortRowKind {
  /* Opens `opens`. */
  Link,
  /* A choice stepped either way. */
  Choice,
  /* A level from least to most, its value a bar. */
  Slider,
  /* An action with no value. */
  Action,
  /* Waits for the key, the button or the controller to take; back gives the
     game's own back, or lets the controller go. */
  Binding,
  /* The game's own setting, its value the item `retail_value` shows. */
  RetailChoice,
  /* The game's own volume, its value the bar `retail_value`. */
  RetailVolume
};

struct PortOptionRow {
  /* A port row's item is "port_option_<key>"; a game setting's is the
     game's own label item, `key`. */
  std::string key;
  std::string label;
  PortPage page;
  PortRowKind kind;
  /* One line for the page's foot. */
  std::string help;
  /* The heading the row is under, shown over the first of its rows. */
  std::string_view group;
  PortPage opens = PortPage::Hub;
  /* The value item and the gamevar its commands step, of a game setting. */
  std::string_view retail_value;
  std::string_view gamevar;
  /* Only where the host's window is not the display (desktop). */
  bool desktop_only = false;

  bool bar() const {
    return kind == PortRowKind::Slider || kind == PortRowKind::RetailVolume;
  }
  bool retail() const {
    return kind == PortRowKind::RetailChoice ||
           kind == PortRowKind::RetailVolume;
  }
};

/* The keys of numbered rows. */
inline constexpr std::string_view kPlayerRowKey = "player_";
inline constexpr std::string_view kDeviceRowKey = "device_";
inline constexpr std::string_view kModRowKey = "mod_";
inline constexpr std::string_view kKeyBindingRowKey = "binding_";
inline constexpr std::string_view kPadBindingRowKey = "pad_";
/* The most devices the page lists: eight controllers and the four keyboards.
   Its rows stand for the devices there are, in order; the rest are not shown
   (port_option_shown). */
inline constexpr unsigned kDeviceRows = 12u;
/* The rows for mods, which stand for the ones on screen (list_window.hpp): the
   menu has no room for a row of each. */
inline constexpr unsigned kModRows = 12u;
/* The number after `prefix` in `key`, or -1. */
int port_row_number(std::string_view key, std::string_view prefix);

/* The rows this host offers on `page`, in screen order. */
std::vector<const PortOptionRow *> port_option_rows(PortPage page);
const PortOptionRow *port_option_row(std::string_view key);
/* The port's row an item named `item` stands for; not a game setting. */
const PortOptionRow *port_option_row_of_item(std::string_view item);
std::string port_option_item(const PortOptionRow &row);

} // namespace x2::native

#endif
