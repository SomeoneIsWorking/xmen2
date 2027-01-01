#include "port_option_rows.hpp"

#include "../input/binding_capture.hpp"
#include "../input/keyboard_binding_labels.hpp"
#include "../input/pad_binding_rows.hpp"
#include "../input/player_seats.hpp"
#include "binding_rows.h"
#include "button_look.h"
#include "dinput_pad.h"
#include "display_geometry.h"
#include "game_update.hpp"
#include "gpu_brightness.h"
#include "gpu_multisample.h"
#include "gpu_shadow.h"
#include "live_resolution.h"
#include "mods_page.hpp"
#include "pad_glyphs.h"
#include "prompt_glyphs.h"
#include "prompt_labels.h"
#include "render_size.h"
#include "resolution_ladder.h"
#include "retail_front_end.hpp"
#include "settings_store.h"
#include "x2_log.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

namespace x2::native {
namespace {

using x2::config::ButtonArt;
using x2::config::Settings;

/* A cyclic choice of `count` values stepped by `direction`. */
unsigned cycle(unsigned value, unsigned count, int direction) {
  return direction < 0 ? (value + count - 1u) % count : (value + 1u) % count;
}

/* A percentage stepped by `step` inside [low, high], wrapping at the ends. */
unsigned percent_step(unsigned value, unsigned low, unsigned high,
                      unsigned step, int direction) {
  if (direction > 0) {
    const unsigned next = low + ((value - low) / step + 1u) * step;
    return next > high ? low : next;
  }
  if (value <= low) {
    return low + ((high - low) / step) * step;
  }
  return low + ((value - low - 1u) / step) * step;
}

std::string percent(unsigned value) { return std::to_string(value) + "%"; }

/* The player the seat's pages show; not saved. */
std::atomic<unsigned> g_seat{0u};
std::atomic<unsigned> g_first_mod{0u};

using x2::input::Kind;
using x2::input::player_seats;
using x2::input::SeatDevice;

std::string device_label(const SeatDevice &device) {
  if (device.kind == Kind::keyboard) {
    return "Keyboard " + std::to_string(device.keyboard + 1u);
  }
  return device.connected ? device.name : "Unplugged controller";
}

/* What the Devices page lists: what is plugged in, and an unplugged controller
   that still has its player. */
std::optional<SeatDevice> listed_device(const PortOptionRow &row) {
  const int n = port_row_number(row.key, kDeviceRowKey);
  if (n <= 0) {
    return std::nullopt;
  }
  std::vector<SeatDevice> devices = player_seats().devices();
  std::erase_if(devices, [](const SeatDevice &device) {
    return !device.connected &&
           (device.kind == Kind::keyboard || !device.player);
  });
  const auto at = static_cast<std::size_t>(n - 1);
  return at < devices.size() ? std::optional(devices[at]) : std::nullopt;
}

/* The place in the list of the mod a row of the Mods page stands for. */
std::optional<std::size_t> mod_index(std::string_view key) {
  const int n = port_row_number(key, kModRowKey);
  return n > 0 ? std::optional(g_first_mod + static_cast<std::size_t>(n - 1))
               : std::nullopt;
}
std::optional<ModRow> listed_mod(const PortOptionRow &row) {
  const auto at = mod_index(row.key);
  return at ? mods_page_row(*at) : std::nullopt;
}

/* The set of keys the seat plays with. */
std::optional<unsigned> seat_keyboard(unsigned seat) {
  const auto device = player_seats().device(seat, Kind::keyboard);
  return device ? std::optional(device->keyboard) : std::nullopt;
}

/* What `seat` holds, in one line. */
std::string seat_summary(unsigned seat) {
  std::string out;
  if (const auto keyboard = player_seats().device(seat, Kind::keyboard)) {
    out = device_label(*keyboard);
  }
  if (player_seats().device(seat, Kind::gamepad)) {
    out += out.empty() ? "Controller" : " + Controller";
  }
  return out.empty() ? "No device" : out;
}

std::string controller_label(unsigned seat) {
  const auto pad = player_seats().device(seat, Kind::gamepad);
  return pad ? device_label(*pad) : "None";
}

/* The capture waiting for `row` of the shown seat. */
bool waits_for(x2::input::CaptureDevice device, int row) {
  const auto waiting = x2::input::binding_capture_target();
  return waiting && waiting->device == device &&
         waiting->row == static_cast<unsigned>(row);
}

/* A key's name as it fits on its cap, which holds no space
   (keycap_run.cpp): "Left Shift" is "LShift", "Keypad 4" "Num4". */
std::string cap_name(std::string name) {
  for (const auto &[whole, brief] :
       {std::pair{"Keypad ", "Num"}, {"Left ", "L"}, {"Right ", "R"}}) {
    const std::string_view prefix = whole;
    if (name.compare(0, prefix.size(), prefix) == 0) {
      name.replace(0, prefix.size(), brief);
    }
  }
  std::erase(name, ' ');
  return name;
}

std::string waiting_for_button() {
  return "Press a button (" +
         std::to_string(x2::input::binding_capture_seconds_left()) + ")";
}

class Queue {
public:
  void push(const PortOptionRow *row, int direction) {
    const std::lock_guard<std::mutex> hold(lock_);
    steps_.emplace_back(row, direction);
  }
  std::deque<std::pair<const PortOptionRow *, int>> take() {
    const std::lock_guard<std::mutex> hold(lock_);
    return std::exchange(steps_, {});
  }

private:
  std::mutex lock_;
  std::deque<std::pair<const PortOptionRow *, int>> steps_;
};

Queue g_queue;

bool save(char *why, int whyn) {
  return x2::config::settings_store_save(why, whyn) != 0;
}

/* A setting with nothing live to apply: change, save, or put it back. */
template <typename Change>
bool stored(Settings *settings, Change &&change, char *why, int whyn) {
  const Settings before = *settings;
  change(*settings);
  if (save(why, whyn)) {
    return true;
  }
  *settings = before;
  return false;
}

bool shadows(Settings *settings, bool quality, int direction, char *why,
             int whyn) {
  const bool saved = stored(
      settings,
      [&](Settings &s) {
        if (!quality) {
          s.dynamic_shadows ^= 1u;
        } else if (direction > 0) {
          s.shadow_resolution =
              s.shadow_resolution >= 4096u
                  ? 512u
                  : static_cast<std::uint16_t>(s.shadow_resolution * 2u);
        } else {
          s.shadow_resolution =
              s.shadow_resolution <= 512u
                  ? 4096u
                  : static_cast<std::uint16_t>(s.shadow_resolution / 2u);
        }
      },
      why, whyn);
  gpu_shadow_configure(settings->dynamic_shadows, settings->shadow_resolution);
  return saved;
}

/* The next number of samples this device has, wrapping through off. */
std::uint8_t next_anti_aliasing(unsigned samples, int direction) {
  static constexpr unsigned kChoices[] = {0u, 2u, 4u, 8u};
  const unsigned shown = x2::gpu::gpu_multisample_supported(samples);
  auto at = static_cast<unsigned>(std::ranges::find(kChoices, shown) -
                                  std::begin(kChoices));
  do {
    at = cycle(at, std::size(kChoices), direction);
  } while (x2::gpu::gpu_multisample_supported(kChoices[at]) != kChoices[at]);
  return static_cast<std::uint8_t>(kChoices[at]);
}

bool anti_aliasing(Settings *settings, bool textures, int direction, char *why,
                   int whyn) {
  const bool saved = stored(
      settings,
      [&](Settings &s) {
        if (textures) {
          s.smooth_textures = s.smooth_textures == 0;
        } else {
          s.anti_aliasing = next_anti_aliasing(s.anti_aliasing, direction);
        }
      },
      why, whyn);
  x2::gpu::gpu_multisample_configure(settings->anti_aliasing,
                                     settings->smooth_textures != 0);
  return saved;
}

bool brightness(Settings *settings, int direction, char *why, int whyn) {
  using namespace x2::config;
  const bool saved = stored(
      settings,
      [direction](Settings &s) {
        const int next =
            s.brightness + direction * static_cast<int>(kBrightnessStep);
        s.brightness = static_cast<std::uint8_t>(
            std::clamp(next, static_cast<int>(kBrightnessMin),
                       static_cast<int>(kBrightnessMax)));
      },
      why, whyn);
  x2::gpu::gpu_brightness_configure(settings->brightness);
  return saved;
}

bool apply(const PortOptionRow &row, int direction, SDL_Window *window,
           char *why, int whyn) {
  Settings *settings = x2::config::settings_store();
  const std::string_view key = row.key;
  if (key == "resolution" || key == "window_mode") {
    const Settings before = *settings;
    if (key == "resolution") {
      x2::presentation::live_resolution_select(settings, window, direction);
    } else {
      settings->window_mode = static_cast<x2::config::WindowMode>(
          cycle(static_cast<unsigned>(settings->window_mode), 3u, direction));
      x2::presentation::render_size_resolve(settings, window);
    }
    return x2::presentation::live_resolution_apply(window, settings, &before,
                                                   why, whyn) != 0;
  }
  if (key == "brightness") {
    return brightness(settings, direction, why, whyn);
  }
  if (key == "anti_aliasing" || key == "smooth_textures") {
    return anti_aliasing(settings, key == "smooth_textures", direction, why,
                         whyn);
  }
  if (key == "button_art") {
    return stored(
        settings,
        [](Settings &s) {
          s.button_art = s.button_art == ButtonArt::Kenney ? ButtonArt::Outlined
                                                           : ButtonArt::Kenney;
        },
        why, whyn);
  }
  if (key == "shadows" || key == "shadow_quality") {
    return shadows(settings, key == "shadow_quality", direction, why, whyn);
  }
  if (key == "update") {
    game_update_choose();
    return true;
  }
  if (row.page == PortPage::Mods) {
    if (const auto at = mod_index(key)) {
      mods_page_step(*at);
    } else {
      mods_page_choose(key, window);
    }
    return true;
  }
  std::string reason;
  const unsigned seat = g_seat;
  const auto told = [&](bool done) {
    std::snprintf(why, static_cast<std::size_t>(whyn), "%s", reason.c_str());
    return done;
  };
  if (row.page == PortPage::Devices) {
    const auto device = listed_device(row);
    return device &&
           told(player_seats().step(*settings, device->id, direction, &reason));
  }
  if (key == "seat_keyboard") {
    return told(
        player_seats().step_keyboard(*settings, seat, direction, &reason));
  }
  if (key == "seat_controller") {
    return told(player_seats().release_pad(*settings, seat, &reason));
  }
  if (row.page == PortPage::Keys) {
    const auto profile = seat_keyboard(seat);
    if (!profile) {
      reason = "this player has no keyboard";
      return told(false);
    }
    const int n = port_row_number(key, kKeyBindingRowKey);
    return stored(
        settings,
        [n, profile](Settings &s) {
          x2::config::KeyboardProfile &keys = s.keyboard_profile[*profile];
          if (n >= 0) {
            x2::config::keyboard_profile_restore_row(&keys,
                                                     static_cast<unsigned>(n));
          } else {
            x2::config::keyboard_profile_restore_all(&keys);
          }
        },
        why, whyn);
  }
  if (row.page == PortPage::Buttons) {
    const int n = port_row_number(key, kPadBindingRowKey);
    return stored(
        settings,
        [n, seat](Settings &s) {
          if (n >= 0) {
            x2::input::pad_binding_restore(s.pad_profile[seat],
                                           static_cast<unsigned>(n));
          } else {
            s.pad_profile[seat] = {};
          }
        },
        why, whyn);
  }
  return stored(
      settings,
      [&](Settings &s) {
        X2HudSettings &hud = s.hud;
        if (key == "hud_layout") {
          hud.layout = static_cast<X2HudLayout>(
              cycle(static_cast<unsigned>(hud.layout), 3u, direction));
        } else if (key == "hud_vitals") {
          hud.vitals_scale_percent =
              percent_step(hud.vitals_scale_percent, X2_HUD_SCALE_MIN,
                           X2_HUD_SCALE_MAX, 25u, direction);
        } else if (key == "hud_potions") {
          hud.potions_scale_percent =
              percent_step(hud.potions_scale_percent, X2_HUD_SCALE_MIN,
                           X2_HUD_SCALE_MAX, 25u, direction);
        } else if (key == "hud_portraits") {
          hud.portraits_scale_percent =
              percent_step(hud.portraits_scale_percent, X2_HUD_SCALE_MIN,
                           X2_HUD_SCALE_MAX, 25u, direction);
        } else if (key == "hud_inset") {
          hud.safe_inset_percent = percent_step(
              hud.safe_inset_percent, 0u, X2_HUD_INSET_MAX, 2u, direction);
        } else if (key == "touch_controls") {
          s.touch_controls = static_cast<std::uint8_t>(
              cycle(s.touch_controls, x2::config::kTouchControlsAlways + 1u,
                    direction));
        } else if (key == "extraction_revive") {
          s.extraction_revive = static_cast<x2::config::ExtractionRevive>(
              cycle(static_cast<unsigned>(s.extraction_revive), 3u, direction));
        } else if (key == "lan_games") {
          s.lan_games ^= 1u;
        } else if (key == "mods_shared") {
          s.mods_shared ^= 1u;
        } else if (key == "update_check") {
          s.update_check ^= 1u;
        } else if (key == "boot") {
          s.boot_mode = static_cast<x2::config::BootMode>(
              cycle(static_cast<unsigned>(s.boot_mode), 3u, direction));
        }
      },
      why, whyn);
}

} // namespace

void port_option_show_seat(unsigned seat) {
  g_seat = std::min(seat, x2::config::kSettingsPlayers - 1u);
}

unsigned port_option_seat() { return g_seat; }

void port_option_show_mods(unsigned first) { g_first_mod = first; }

std::uint32_t port_option_pad_code(const PortOptionRow &row) {
  const int n = port_row_number(row.key, kPadBindingRowKey);
  return n < 0 ? 0u
               : x2::input::pad_binding_code(
                     x2::config::settings_store()->pad_profile[g_seat],
                     static_cast<unsigned>(n));
}

PadMake port_option_make() {
  const auto pad = player_seats().device(g_seat, Kind::gamepad);
  return pad && pad->pad >= 0 ? dinput_pad_make(pad->pad) : button_look_make();
}

std::uint8_t port_option_glyph(const PortOptionRow &row) {
  const int n = port_row_number(row.key, kPadBindingRowKey);
  if (n < 0 || !prompt_glyphs_enabled() ||
      waits_for(x2::input::CaptureDevice::Controller, n)) {
    return 0u;
  }
  const std::uint8_t glyph = pad_glyph_code(port_option_pad_code(row));
  return glyph != 0u && prompt_glyph_available(glyph) != 0 ? glyph : 0u;
}

std::string port_option_drawn_value(const PortOptionRow &row) {
  const std::string value = port_option_value(row);
  const int n = port_row_number(row.key, kKeyBindingRowKey);
  if (n >= 0 && prompt_glyphs_enabled() &&
      !waits_for(x2::input::CaptureDevice::Keyboard, n)) {
    std::string name = cap_name(value);
    const auto profile = seat_keyboard(g_seat);
    const int picture =
        profile
            ? key_picture(
                  value.c_str(),
                  x2::input::keyboard_binding_key(
                      x2::config::settings_store()->keyboard_profile[*profile],
                      static_cast<unsigned>(n)))
            : -1;
    if (picture >= 0) {
      char text[kKeyPictureText];
      key_picture_text(picture, text);
      name = text;
    }
    const std::string label = "[" + name + "]";
    std::uint8_t cap[64];
    if (prompt_label_rewrite(
            reinterpret_cast<const std::uint8_t *>(label.c_str()), cap,
            sizeof cap) == PromptLabelStyle::Keycap) {
      return reinterpret_cast<const char *>(cap);
    }
  }
  return value;
}

bool port_option_shown(const PortOptionRow &row) {
  if (mod_index(row.key)) {
    return listed_mod(row).has_value();
  }
  return row.page != PortPage::Devices || listed_device(row).has_value();
}

std::string port_option_label(const PortOptionRow &row) {
  if (const auto mod = listed_mod(row)) {
    return mod->from.empty() ? mod->name
                             : mod->name + " (from " + mod->from + ")";
  }
  const auto device = listed_device(row);
  return device ? device_label(*device) : row.label;
}

bool port_option_in_use(const PortOptionRow &row) {
  const auto device = listed_device(row);
  return device && device->in_use;
}

std::string port_option_value(const PortOptionRow &row) {
  const Settings &s = *x2::config::settings_store();
  const std::string_view key = row.key;
  const unsigned seat = g_seat;
  if (const int n = port_row_number(key, kPlayerRowKey); n > 0) {
    return seat_summary(static_cast<unsigned>(n - 1));
  }
  if (row.page == PortPage::Devices) {
    const auto device = listed_device(row);
    return device && device->player
               ? "Player " + std::to_string(*device->player + 1u)
               : "Nobody";
  }
  if (const auto mod = listed_mod(row)) {
    return mod->on ? "On" : "Off";
  }
  if (key == "devices") {
    return port_option_shown(*port_option_row(std::string(kDeviceRowKey) + "1"))
               ? ""
               : "None";
  }
  if (key == "seat_keyboard") {
    const auto profile = seat_keyboard(seat);
    return profile ? "Keyboard " + std::to_string(*profile + 1u) : "None";
  }
  if (key == "seat_controller") {
    return waits_for(x2::input::CaptureDevice::Seat, 0)
               ? waiting_for_button()
               : controller_label(seat);
  }
  if (key == "keys") {
    return seat_keyboard(seat) ? "" : "No keyboard";
  }
  if (key == "update") {
    return game_update_value();
  }
  if (row.kind == PortRowKind::Link || row.kind == PortRowKind::Action ||
      row.retail()) {
    return {};
  }
  if (const int n = port_row_number(key, kKeyBindingRowKey); n >= 0) {
    if (waits_for(x2::input::CaptureDevice::Keyboard, n)) {
      return "Press a key";
    }
    const auto profile = seat_keyboard(seat);
    return profile ? x2::input::keyboard_binding_label(
                         s.keyboard_profile[*profile], static_cast<unsigned>(n))
                   : std::string();
  }
  if (const int n = port_row_number(key, kPadBindingRowKey); n >= 0) {
    return waits_for(x2::input::CaptureDevice::Controller, n)
               ? waiting_for_button()
               : x2::input::pad_code_name(port_option_pad_code(row));
  }
  if (key == "resolution") {
    char label[16];
    unsigned width = 0;
    unsigned height = 0;
    x2::presentation::resolution_label(s.render_lines, label, sizeof label);
    x2::presentation::live_resolution_rendered(&s, &width, &height);
    return std::string(label) + " (" + std::to_string(width) + "x" +
           std::to_string(height) + ")";
  }
  if (key == "window_mode") {
    return x2::config::window_mode_label(s.window_mode);
  }
  if (key == "brightness") {
    return percent(s.brightness);
  }
  if (key == "anti_aliasing") {
    const unsigned samples =
        x2::gpu::gpu_multisample_supported(s.anti_aliasing);
    return samples != 0 ? std::to_string(samples) + "x" : "Off";
  }
  if (key == "button_art") {
    return s.button_art == ButtonArt::Kenney ? "Kenney" : "Outlined";
  }
  if (key == "smooth_textures") {
    return s.smooth_textures ? "On" : "Off";
  }
  if (key == "shadows") {
    return s.dynamic_shadows ? "On" : "Off";
  }
  if (key == "shadow_quality") {
    return std::to_string(s.shadow_resolution);
  }
  if (key == "hud_layout") {
    return x2_hud_layout_label(s.hud.layout);
  }
  if (key == "hud_vitals") {
    return percent(s.hud.vitals_scale_percent);
  }
  if (key == "hud_potions") {
    return percent(s.hud.potions_scale_percent);
  }
  if (key == "hud_portraits") {
    return percent(s.hud.portraits_scale_percent);
  }
  if (key == "hud_inset") {
    return percent(s.hud.safe_inset_percent);
  }
  if (key == "touch_controls") {
    return x2::config::touch_controls_label(s.touch_controls);
  }
  if (key == "extraction_revive") {
    return x2::config::extraction_revive_label(s.extraction_revive);
  }
  if (key == "lan_games") {
    return s.lan_games ? "On" : "Off";
  }
  if (key == "mods_shared") {
    return s.mods_shared ? "On" : "Off";
  }
  if (key == "update_check") {
    return s.update_check ? "On" : "Off";
  }
  if (key == "boot") {
    return x2::config::boot_mode_label(s.boot_mode);
  }
  return {};
}

float port_option_level(const PortOptionRow &row) {
  using namespace x2::config;
  return row.kind == PortRowKind::Slider
             ? static_cast<float>(settings_store()->brightness -
                                  kBrightnessMin) /
                   static_cast<float>(kBrightnessMax - kBrightnessMin)
             : 0.0F;
}

void port_option_choose(const CPU &cpu, const PortOptionRow &row,
                        int direction) {
  const auto console = [&](const std::string &command) {
    if (!x2::retail::FrontEnd::queue_command(cpu, command)) {
      x2_log_error("PORT OPTIONS: the console refused \"%s\".\n",
                   command.c_str());
    }
  };
  if (row.retail()) {
    /* setincrement goes round a choice; setdecrement stops at its first
       value and leaves an On/Off setting alone. */
    const bool down = row.kind == PortRowKind::RetailVolume && direction < 0;
    console((down ? "setdecrement " : "setincrement ") +
            std::string(row.gamevar));
    return;
  }
  if (row.kind == PortRowKind::Binding && direction > 0) {
    using x2::input::CaptureDevice;
    const unsigned seat = g_seat;
    if (const int n = port_row_number(row.key, kPadBindingRowKey); n >= 0) {
      x2::input::binding_capture_begin(
          {CaptureDevice::Controller, seat, static_cast<unsigned>(n)});
    } else if (row.page == PortPage::Seat) {
      x2::input::binding_capture_begin({CaptureDevice::Seat, seat, 0u});
    } else if (const auto profile = seat_keyboard(seat)) {
      x2::input::binding_capture_begin(
          {CaptureDevice::Keyboard, *profile,
           static_cast<unsigned>(port_row_number(row.key, kKeyBindingRowKey))});
    }
    return;
  }
  g_queue.push(&row, direction);
}

void port_option_save_retail(const CPU &cpu) {
  /* The script retail Accept runs (0x005f1c93). */
  if (!x2::retail::FrontEnd::queue_command(cpu,
                                           "runscript saveloadProcess(2)")) {
    x2_log_error("PORT OPTIONS: the console refused to save the game's "
                 "settings.\n");
  }
}

void port_options_service(SDL_Window *window) {
  mods_page_service();
  for (const auto &[row, direction] : g_queue.take()) {
    char why[256] = "";
    if (apply(*row, direction, window, why, static_cast<int>(sizeof why))) {
      x2_log_info("PORT OPTIONS: %s is now %s.\n", row->label.c_str(),
                  port_option_value(*row).c_str());
    } else {
      x2_log_error("PORT OPTIONS: %s was not changed: %s.\n",
                   row->label.c_str(), why);
    }
  }
}

} // namespace x2::native
