#include "port_option_catalog.hpp"

#include "../input/binding_rows.h"
#include "../input/pad_binding_rows.hpp"
#include "display_geometry.h"
#include "game_update.hpp"
#include "gpu_multisample.h"
#include "mods_page.hpp"
#include "settings.h"

#include <algorithm>

namespace x2::native {
namespace {

constexpr std::string_view kItemPrefix = "port_option_";

/* The bindings under their headings, by the game's row numbers. */
struct BindingGroup {
  std::string_view heading;
  std::vector<unsigned> rows;
};
const std::vector<BindingGroup> &binding_groups() {
  static const std::vector<BindingGroup> groups = {
      {"Move", {0u, 1u, 2u, 3u, 25u}},
      {"Fight", {4u, 5u, 6u, 7u, 8u, 27u, 9u, 10u, 24u}},
      {"Team", {11u, 12u, 13u, 14u, 15u, 26u}},
      {"Camera", {19u, 20u, 21u, 22u, 28u}},
      {"Quick Powers",
       {30u, 29u, 31u, 32u, 33u, 34u, 35u, 36u, 37u, 38u, 39u, 40u, 41u}},
      {"Game", {17u, 18u, 16u, 23u}},
  };
  return groups;
}

class Catalog {
public:
  Catalog() {
    hub();
    settings();
    controls();
  }
  const std::vector<PortOptionRow> &rows() const { return rows_; }

private:
  void link(PortPage on, std::string key, std::string label, PortPage opens,
            std::string help) {
    rows_.push_back({std::move(key),
                     std::move(label),
                     on,
                     PortRowKind::Link,
                     std::move(help),
                     {},
                     opens,
                     {},
                     {},
                     false});
  }
  void port(PortPage on, std::string key, std::string label, std::string help,
            PortRowKind kind = PortRowKind::Choice, bool desktop_only = false) {
    rows_.push_back({std::move(key),
                     std::move(label),
                     on,
                     kind,
                     std::move(help),
                     {},
                     PortPage::Hub,
                     {},
                     {},
                     desktop_only});
  }
  void game(PortPage on, std::string item, std::string label,
            std::string_view value, std::string_view gamevar, std::string help,
            PortRowKind kind = PortRowKind::RetailChoice) {
    rows_.push_back({std::move(item),
                     std::move(label),
                     on,
                     kind,
                     std::move(help),
                     {},
                     PortPage::Hub,
                     value,
                     gamevar,
                     false});
  }

  void hub() {
    const PortPage on = PortPage::Hub;
    link(on, "audio", "Audio", PortPage::Audio,
         "Volumes, combat music and subtitles");
    link(on, "video", "Video", PortPage::Video,
         "Resolution, window and shadows");
    link(on, "camera", "Camera", PortPage::Camera,
         "How the camera follows the team");
    link(on, "hud", "HUD", PortPage::Hud,
         "Where the health, potions and portraits sit");
    link(on, "controls", "Controls", PortPage::Controls,
         "Players, keys, buttons and touch");
    link(on, "gameplay", "Gameplay", PortPage::Gameplay,
         "Revival, LAN games and how the game starts");
    link(on, "mods", "Mods", PortPage::Mods,
         "Added heroes, costumes and looks");
    link(on, "updates", "Updates", PortPage::Updates,
         "New versions of this port");
  }

  void settings() {
    PortPage on = PortPage::Audio;
    game(on, "label_effects_volume", "Effects Volume", "fx_vol", "sfxvolume",
         "Powers, impacts and voices", PortRowKind::RetailVolume);
    game(on, "label_music_volume", "Music Volume", "music_vol", "musicvolume",
         "Music in menus and levels", PortRowKind::RetailVolume);
    game(on, "label_combat_music", "Combat Music", "combat_music", "music",
         "Change the music when a fight starts");
    game(on, "label_subtitles", "Subtitles", "subtitles", "subtitles",
         "Show the words of voices and movies");

    on = PortPage::Video;
    port(on, "resolution", "Resolution",
         "Auto follows the size of the screen or window");
    port(on, "window_mode", "Window Mode",
         "A window, a borderless window or the whole display",
         PortRowKind::Choice, true);
    port(on, "brightness", "Brightness", "The middle is the game's own picture",
         PortRowKind::Slider);
    port(on, "anti_aliasing", "Anti-aliasing",
         "Smooths the jagged edges of characters and scenery");
    if (x2::gpu::gpu_multisample_every_sample_offered()) {
      port(on, "smooth_textures", "Smooth Textures",
           "Anti-aliasing inside textures too, heavy on the graphics card");
    }
    port(on, "shadows", "Dynamic Shadows",
         "Characters cast real shadows on the level");
    port(on, "shadow_quality", "Shadow Quality",
         "Higher is sharper and asks more of the graphics card");

    on = PortPage::Camera;
    game(on, "label_view_angle", "View Angle", "view_angle", "view_angle",
         "How high the camera sits");
    game(on, "label_view_cycle", "View Cycle", "view_cycle", "view_cycle",
         "Let the camera change its angle by itself");
    game(on, "label_view_follow", "View Follow", "view_follow", "view_follow",
         "Turn the camera with the hero");
    game(on, "label_view_shake", "View Shake", "view_shake", "view_shake",
         "Shake the camera on heavy hits");

    on = PortPage::Hud;
    port(on, "hud_layout", "HUD Layout",
         "Retail keeps the 2005 places, Mobile clears the thumbs");
    port(on, "hud_vitals", "Health Size", "Size of the health and energy");
    port(on, "hud_potions", "Potion Size", "Size of the potion counters");
    port(on, "hud_portraits", "Portrait Size", "Size of the team portraits");
    port(on, "hud_inset", "Edge Spacing",
         "Room between the HUD and the edge of the screen");

    on = PortPage::Gameplay;
    port(on, "extraction_revive", "Extraction Revive",
         "What an extraction point does for a fallen team");
    port(on, "lan_games", "LAN Games",
         "Anyone on this network can join. Off: friends only");
    port(on, "boot", "Start At", "Where the game goes when it is launched");

    on = PortPage::Mods;
    port(on, "mods_add", "Add a Mod", "A ZIP or 7z file, as it was downloaded",
         PortRowKind::Action);
    port(on, "mods_add_folder", "Add a Folder",
         "A mod that is already unpacked", PortRowKind::Action, true);
    port(on, "mods_shared", "Share with Friends",
         "Friends who join can copy the mods that are on");
    port(on, "mods_remove", "Remove Mods That Are Off",
         "Deletes their files. The installed game stays as it is",
         PortRowKind::Action);
    for (unsigned i = 1; i <= kModRows; ++i) {
      port(on, std::string(kModRowKey) + std::to_string(i),
           "Mod " + std::to_string(i),
           "Counts from the next game or level that is loaded");
    }

    on = PortPage::Updates;
    port(on, "update", "New Version", "Saves and settings stay as they are",
         PortRowKind::Action);
    port(on, "update_check", "Look by Itself",
         "Once a day, when the game starts");
  }

  void controls() {
    PortPage on = PortPage::Controls;
    for (unsigned i = 1; i <= x2::config::kSettingsPlayers; ++i) {
      link(on, std::string(kPlayerRowKey) + std::to_string(i),
           "Player " + std::to_string(i), PortPage::Seat,
           "The keyboard and controller of this player, and what they do");
      rows_.back().group = "Players";
    }
    link(on, "devices", "Devices", PortPage::Devices,
         "Which player each keyboard and controller plays for");
    rows_.back().group = "Players";
    game(on, "label_vibration", "Vibration", "vibration", "vibration",
         "Rumble the controller on hits");
    rows_.back().group = "Every Player";
    port(on, "touch_controls", "Touch Controls",
         "Automatic shows them when a finger is playing");
    rows_.back().group = "Every Player";
    port(on, "button_art", "Button Art",
         "Kenney: pictures by Kenney, kenney.nl. Outlined: dark, with a rim");
    rows_.back().group = "Every Player";

    on = PortPage::Devices;
    for (unsigned i = 1; i <= kDeviceRows; ++i) {
      port(on, std::string(kDeviceRowKey) + std::to_string(i),
           "Device " + std::to_string(i),
           "The player it plays for, from now on. It counts at once");
    }

    on = PortPage::Seat;
    port(on, "seat_keyboard", "Keyboard",
         "The set of keys this player uses, of those nobody holds");
    port(on, "seat_controller", "Controller",
         "Select, then press any button on it. Left lets it go",
         PortRowKind::Binding);
    link(on, "keys", "Keys", PortPage::Keys,
         "Choose this player's key for every action");
    link(on, "buttons", "Buttons", PortPage::Buttons,
         "Choose this player's button for every action");

    const std::vector<unsigned> &pads = x2::input::pad_binding_rows();
    for (const BindingGroup &group : binding_groups()) {
      for (const unsigned row : group.rows) {
        binding(PortPage::Keys, kKeyBindingRowKey, row, group.heading,
                "Select, then press a key. Delete clears, Left restores");
        if (std::find(pads.begin(), pads.end(), row) != pads.end()) {
          binding(PortPage::Buttons, kPadBindingRowKey, row, group.heading,
                  "Select, then press a button. Left restores");
          /* "Attack / Power 1": the power stays with the button's place. */
          std::string &label = rows_.back().label;
          if (row >= 4u && row <= 7u) {
            label.erase(std::min(label.find(" / "), label.size()));
          }
        }
      }
    }
    port(PortPage::Keys, "restore_all", "Restore All Defaults",
         "Give every action the game's own key", PortRowKind::Action);
    rows_.back().group = "Defaults";
    port(PortPage::Buttons, "pad_restore_all", "Restore All Defaults",
         "Give every action the console's own button", PortRowKind::Action);
    rows_.back().group = "Defaults";
  }

  void binding(PortPage on, std::string_view prefix, unsigned row,
               std::string_view group, std::string help) {
    port(on, std::string(prefix) + std::to_string(row),
         x2::input::input_binding_row_display_label(row), std::move(help),
         PortRowKind::Binding);
    rows_.back().group = group;
  }

  std::vector<PortOptionRow> rows_;
};

const std::vector<PortOptionRow> &rows() {
  static const Catalog catalog;
  return catalog.rows();
}

} // namespace

int port_row_number(std::string_view key, std::string_view prefix) {
  if (key.size() <= prefix.size() || key.substr(0, prefix.size()) != prefix) {
    return -1;
  }
  int value = 0;
  for (const char c : key.substr(prefix.size())) {
    if (c < '0' || c > '9') {
      return -1;
    }
    value = value * 10 + (c - '0');
  }
  return value;
}

std::vector<const PortOptionRow *> port_option_rows(PortPage page) {
  const bool host_is_display = x2::presentation::host_window_fills_display();
  std::vector<const PortOptionRow *> out;
  for (const PortOptionRow &row : rows()) {
    const bool updates =
        row.page == PortPage::Updates || row.opens == PortPage::Updates;
    const bool mods = row.page == PortPage::Mods || row.opens == PortPage::Mods;
    if (row.page == page && !(row.desktop_only && host_is_display) &&
        (!updates || game_update_offered()) && (!mods || mods_offered())) {
      out.push_back(&row);
    }
  }
  return out;
}

const PortOptionRow *port_option_row(std::string_view key) {
  for (const PortOptionRow &row : rows()) {
    if (row.key == key) {
      return &row;
    }
  }
  return nullptr;
}

const PortOptionRow *port_option_row_of_item(std::string_view item) {
  if (item.substr(0, kItemPrefix.size()) != kItemPrefix) {
    return nullptr;
  }
  return port_option_row(item.substr(kItemPrefix.size()));
}

std::string port_option_item(const PortOptionRow &row) {
  return row.retail() ? row.key : std::string(kItemPrefix) + row.key;
}

} // namespace x2::native
