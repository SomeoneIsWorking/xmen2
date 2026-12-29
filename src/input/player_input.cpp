#include "player_input.h"
#include "../native/x2_log.h"
#include "device_start.hpp"
#include "driven_menus.hpp"

#include "../gpu/gpu_device.h"
#include "binding_capture.hpp"
#include "dinput8_controller_slots.h"
#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "gameplay_control.h"
#include "input_bindings.h"
#include "pad_binding_rows.hpp"
#include "player_participation.h"
#include "player_participation_policy.h"
#include "player_seats.hpp"
#include "retail_front_end.hpp"
#include "settings_store.h"
#include "x86rt.h"

#include <array>
#include <stdio.h>
#include <string.h>

namespace x2::input {

namespace {
typedef struct {
  uint32_t kind;
  uint32_t code;
} Binding;

_Static_assert(x2::config::kSettingsRows == INPUT_BINDING_ROWS,
               "settings profiles must cover every shipping binding row");

Binding g_keyboard_base[INPUT_BINDING_ROWS];
x2::config::Settings g_last;
int g_have_base;
int g_have_last;
std::array<int, INPUT_PLAYERS> g_last_pad{-2, -2, -2, -2};
std::array<int, INPUT_PLAYERS> g_last_controller_slot{-2, -2, -2, -2};
std::array<int, INPUT_PLAYERS> g_last_keyboard{-2, -2, -2, -2};
/* The controller layout last published for each player. */
x2::config::PadProfile g_last_layout[INPUT_PLAYERS];
x2::input::PlayerParticipationPolicy g_participation;
int g_have_participation;

int capture_keyboard_base(void) {
  unsigned row;
  char why[192];
  uint32_t object =
      input_bindings_object_at(INPUT_SET_MASTER, why, (int)sizeof why);
  if (!object)
    return 0;
  for (row = 0; row < INPUT_BINDING_ROWS; row++)
    if (!input_bindings_read(object, row, 0, &g_keyboard_base[row].kind,
                             &g_keyboard_base[row].code))
      return 0;
  g_have_base = 1;
  return 1;
}

/* The buttons `player`'s controller follows. The menus read the same working
   set a fight does, so while one is up it holds the menus' buttons: A
   chooses and B goes back whatever they do in a fight. The drawn touch controls
   press the console layout's own buttons, so while they feed `pad` it keeps
   that layout whatever the player chose for a controller. With Use Powers held,
   the four powers are on the buttons they are drawn on. */
x2::config::PadProfile pad_layout(const x2::config::Settings &settings,
                                  unsigned player, int pad, bool in_menu) {
  if (player == 0u && player_seats().touch_plays()) {
    return {};
  }
  if (in_menu) {
    return pad_menu_layout();
  }
  const x2::config::PadProfile &own = settings.pad_profile[player];
  const uint32_t power = pad_binding_code(own, kPowerRow);
  const bool casting = pad >= 0 && power >= kPadFirstButton &&
                       dinput_pad_button_uncounted(
                           pad, static_cast<int>(power - kPadFirstButton)) != 0;
  return casting ? pad_power_layout(own) : own;
}

/* `joins`: players whose device pressed Start. */
void sync_participation(CPU *cpu, std::uint8_t joins) {
  x2::input::PlayerParticipationTransition transition;
  if (!g_have_participation) {
    x2::input::player_participation_policy_init(&g_participation);
    g_have_participation = 1;
  }
  const std::uint8_t eligible = player_seats().holders();
  x2::input::player_participation_policy_configure(&g_participation, eligible);
  for (unsigned player = 0; player < INPUT_PLAYERS; player++) {
    if ((joins >> player) & 1u) {
      x2::input::player_participation_policy_note_start(&g_participation,
                                                        player, 1);
      x2::input::player_participation_policy_note_start(&g_participation,
                                                        player, 0);
    }
  }
  transition = x2::input::player_participation_policy_consume(&g_participation);
  x2::native::player_participation_apply(cpu, transition.join,
                                         transition.leave);
  x2::native::player_participation_enforce_eligibility(cpu, eligible);
}

DeviceStartFrame start_frame(const CPU &cpu, bool in_menu) {
  const x2::native::PlayersInGame players =
      x2::native::player_participation_now(&cpu);
  return {.playing = players.seats,
          .in_play = !in_menu && !players.network &&
                     x2_gameplay_control_active(gpu_frames_presented()) != 0,
          .taken = binding_capture_active() || menus_driven()};
}

void publish_player(CPU *cpu, const x2::config::Settings *settings,
                    unsigned player, int keyboard_profile, int controller_slot,
                    const x2::config::PadProfile &layout) {
  const x2::config::KeyboardProfile *profile =
      keyboard_profile >= 0 ? &settings->keyboard_profile[keyboard_profile]
                            : NULL;
  unsigned row;
  uint32_t pad_kind = controller_slot < 0 ? 0u : 3u + (uint32_t)controller_slot;
  static const x2::config::PadProfile menu = pad_menu_layout();
  char why[192];
  const uint32_t menu_set =
      input_bindings_object_at(INPUT_SET_MENU + player, why, (int)sizeof why);

  for (row = 0; row < INPUT_BINDING_ROWS; row++) {
    uint32_t keyboard_kind = 0, keyboard_code = 0, pad_code = 0;
    if (profile) {
      keyboard_kind = g_keyboard_base[row].kind;
      keyboard_code = g_keyboard_base[row].code;
      if (profile->keyboard_set[row]) {
        keyboard_kind = profile->keyboard[row] ? 1u : 0u;
        keyboard_code = profile->keyboard[row];
      }
    }
    if (pad_kind) {
      pad_code = pad_binding_code(layout, row);
    }
    input_bindings_write_player(cpu, player, row, 0, keyboard_kind,
                                keyboard_code);
    input_bindings_write_player(cpu, player, row, INPUT_BINDING_ALT_SLOT,
                                pad_code ? pad_kind : 0u, pad_code);
    /* What the menus' prompts name. */
    const uint32_t menu_code = pad_kind ? pad_binding_code(menu, row) : 0u;
    if (menu_set && menu_code != pad_code) {
      input_bindings_write(cpu, menu_set, row, INPUT_BINDING_ALT_SLOT,
                           menu_code ? pad_kind : 0u, menu_code);
    }
  }
}
} // namespace

void player_input_sync(CPU *cpu) {
  x2::config::Settings *settings;
  std::array<int, INPUT_PLAYERS> controller_slot{};
  x2::config::PadProfile layout[INPUT_PLAYERS];
  unsigned player;
  int changed;

  if (!cpu)
    return;
  dinput_pad_refresh();
  if (!g_have_base && !capture_keyboard_base())
    return;
  settings = x2::config::settings_store();
  player_seats().refresh(*settings);
  const bool in_menu = x2::retail::FrontEnd::active_menu_object(*cpu) != 0u;
  const std::uint8_t joins =
      device_start_service(*cpu, *settings, start_frame(*cpu, in_menu));
  const auto pad = player_seats().pads();
  const auto keyboard = player_seats().keyboards();
  for (player = 0; player < INPUT_PLAYERS; player++) {
    controller_slot[player] =
        pad[player] < 0
            ? -1
            : x2::native::dinput8_controller_slot_for_host_pad(pad[player]);
  }
  changed = !g_have_last || memcmp(&g_last, settings, sizeof g_last) != 0 ||
            g_last_pad != pad || g_last_controller_slot != controller_slot ||
            g_last_keyboard != keyboard;
  for (player = 0; player < INPUT_PLAYERS; player++) {
    layout[player] = pad_layout(*settings, player, pad[player], in_menu);
  }
  changed |= memcmp(g_last_layout, layout, sizeof layout) != 0;
  if (!changed) {
    sync_participation(cpu, joins);
    return;
  }
  for (player = 0; player < INPUT_PLAYERS; player++) {
    publish_player(cpu, settings, player, keyboard[player],
                   controller_slot[player], layout[player]);
  }
  const bool moved = !g_have_last || g_last_pad != pad ||
                     g_last_controller_slot != controller_slot;
  g_last = *settings;
  memcpy(g_last_layout, layout, sizeof layout);
  g_last_pad = pad;
  g_last_controller_slot = controller_slot;
  g_last_keyboard = keyboard;
  g_have_last = 1;
  sync_participation(cpu, joins);
  if (!moved) {
    return;
  }
  x2_log_error("PLAYER-INPUT: published resolved ownership for four "
               "players (host pads %d,%d,%d,%d; guest slots "
               "%d,%d,%d,%d); each physical pad is claimed by at most "
               "one player.\n",
               pad[0], pad[1], pad[2], pad[3], controller_slot[0],
               controller_slot[1], controller_slot[2], controller_slot[3]);
}

int player_input_uses_gamepad(unsigned player) {
  return g_have_last && player < INPUT_PLAYERS &&
         g_last_controller_slot[player] >= 0 &&
         (g_last_keyboard[player] < 0 || player_seats().plays_with_pad(player));
}

int player_input_pad_is_active_source(int pad) {
  unsigned player;
  for (player = 0; player < INPUT_PLAYERS; player++)
    if (g_have_last && g_last_pad[player] == pad &&
        g_last_controller_slot[player] >= 0)
      return player_input_uses_gamepad(player);
  return 0;
}

int player_input_game_keyboard_binding(unsigned row, uint32_t *kind,
                                       uint32_t *code) {
  if (!g_have_base || row >= INPUT_BINDING_ROWS || !kind || !code)
    return 0;
  *kind = g_keyboard_base[row].kind;
  *code = g_keyboard_base[row].code;
  return 1;
}

uint32_t player_input_key(const x2::config::Settings &settings, unsigned set,
                          unsigned row) {
  if (!g_have_base || set >= x2::config::kSettingsKeyboardProfiles ||
      row >= INPUT_BINDING_ROWS) {
    return 0u;
  }
  const x2::config::KeyboardProfile &keys = settings.keyboard_profile[set];
  if (keys.keyboard_set[row]) {
    return keys.keyboard[row];
  }
  return g_keyboard_base[row].kind == 1u ? g_keyboard_base[row].code : 0u;
}

int player_input_resolved_pad(unsigned player) {
  return g_have_last && player < INPUT_PLAYERS ? g_last_pad[player] : -1;
}

} // namespace x2::input
