/* Which device plays for which player: src/input/player_seats.cpp on Lucent's
   rule, over pads that come and go and a settings file that is kept. */
#include "player_seats.hpp"

#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "dinput_system.h"
#include "settings_store.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using x2::config::Settings;
using x2::input::keyboard_device_id;
using x2::input::Kind;
using x2::input::player_seats;
using x2::input::Start;

namespace {

Settings g_settings;
std::array<const char *, DINPUT_PAD_MAX> g_pads{};
int g_synthetic = -1;
int g_drawn = -1;
bool g_keyboard = true;
bool g_disk_full = false;
int g_saves = 0;
int g_checks = 0;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "test_player_seats:%d: %s failed\n", __LINE__, #c); \
      std::exit(1);                                                            \
    }                                                                          \
    ++g_checks;                                                                \
  } while (0)

void fresh() {
  settings_defaults(&g_settings);
  g_pads.fill(nullptr);
  g_synthetic = g_drawn = -1;
  g_keyboard = true;
  g_disk_full = false;
  g_saves = 0;
  player_seats().reset();
}

void refresh() { player_seats().refresh(g_settings); }

bool plays(const char *id, unsigned player) {
  for (const auto &device : player_seats().devices()) {
    if (device.id == id) {
      return device.player == player;
    }
  }
  return false;
}

bool nobodys(const char *id) {
  for (const auto &device : player_seats().devices()) {
    if (device.id == id) {
      return !device.player;
    }
  }
  return false;
}

int saved_player(const char *id) {
  for (const auto &controller : g_settings.controller) {
    if (std::strcmp(controller.id, id) == 0) {
      return controller.player;
    }
  }
  return -1;
}

/* The first pad is player 1's; the next waits for Start or the page. */
void check_arrival() {
  fresh();
  refresh();
  CHECK(player_seats().keyboards()[0] == 0);
  CHECK(player_seats().pads()[0] == -1);
  g_pads[0] = "pad-a";
  g_pads[1] = "pad-b";
  refresh();
  CHECK(player_seats().pads()[0] == 0);
  CHECK(player_seats().pads()[1] == -1);
  CHECK(nobodys("pad-b"));
  CHECK(player_seats().holders() == 0x01u);
  CHECK(g_saves == 0);
}

/* An unplugged pad keeps its player, whatever slot it comes back to, and
   another in its slot does not take it. */
void check_unplugged() {
  fresh();
  g_pads[0] = "pad-a";
  g_pads[1] = "pad-b";
  refresh();
  std::string why;
  CHECK(player_seats().assign(g_settings, "pad-b", 1u, &why));
  g_pads[1] = "pad-c";
  refresh();
  CHECK(player_seats().pads()[1] == -1);
  CHECK(plays("pad-b", 1u));
  CHECK(nobodys("pad-c"));
  CHECK(player_seats().holders() == 0x03u);
  g_pads[3] = "pad-b";
  refresh();
  CHECK(player_seats().pads()[1] == 3);
}

void check_saved() {
  fresh();
  g_pads[0] = "pad-a";
  g_pads[1] = "pad-b";
  refresh();
  std::string why;
  CHECK(player_seats().assign(g_settings, "pad-b", 1u, &why));
  CHECK(player_seats().assign(g_settings, keyboard_device_id(1), 2u, &why));
  CHECK(g_saves == 2);
  CHECK(saved_player("pad-b") == 1);
  CHECK(g_settings.keyboard_player[1] == 2);
  /* A start with the file it left. */
  player_seats().reset();
  refresh();
  CHECK(plays("pad-b", 1u));
  CHECK(player_seats().keyboards()[2] == 1);
  CHECK(player_seats().pads()[0] == 0);
  /* What cannot be saved is not taken. */
  const Settings before = g_settings;
  g_disk_full = true;
  CHECK(!player_seats().assign(g_settings, "pad-b", 3u, &why));
  CHECK(why == "disk full");
  CHECK(plays("pad-b", 1u));
  CHECK(std::memcmp(&before, &g_settings, sizeof before) == 0);
}

/* A file made before this rule, and one that leaves player 1 with nothing. */
void check_older_files() {
  fresh();
  g_settings.keyboard_player[0] = 3;
  std::strcpy(g_settings.controller[2].id, "pad-b");
  g_settings.controller[2].player = 0;
  g_pads[0] = "pad-a";
  refresh();
  CHECK(player_seats().keyboards()[3] == 0);
  CHECK(plays("pad-b", 0u));
  CHECK(nobodys("pad-a"));
  fresh();
  g_settings.keyboard_player[0] = x2::config::kSettingsUnassigned;
  refresh();
  CHECK(player_seats().keyboards()[0] == 0);
}

/* On the page the device goes through the players; passing one by leaves what
   that player held alone. */
void check_step() {
  fresh();
  g_pads[0] = "pad-a";
  g_pads[1] = "pad-b";
  g_pads[2] = "pad-c";
  refresh();
  std::string why;
  CHECK(player_seats().assign(g_settings, "pad-b", 1u, &why));
  CHECK(player_seats().step(g_settings, "pad-c", 1, &why));
  CHECK(plays("pad-c", 0u));
  CHECK(player_seats().step(g_settings, "pad-c", 1, &why));
  CHECK(plays("pad-c", 1u));
  CHECK(plays("pad-a", 0u));
  CHECK(player_seats().step(g_settings, "pad-c", 1, &why));
  CHECK(plays("pad-c", 2u));
  CHECK(plays("pad-a", 0u));
  CHECK(plays("pad-b", 1u));
  CHECK(player_seats().step(g_settings, "pad-c", -1, &why));
  CHECK(plays("pad-c", 1u));
  CHECK(!plays("pad-b", 1u));
}

/* Player 1 always has a device. */
void check_player_one_keeps_one() {
  fresh();
  refresh();
  std::string why;
  CHECK(!player_seats().assign(g_settings, keyboard_device_id(0), std::nullopt,
                               &why));
  CHECK(!why.empty());
  CHECK(player_seats().keyboards()[0] == 0);
  CHECK(player_seats().step_keyboard(g_settings, 0u, 1, &why));
  CHECK(player_seats().keyboards()[0] == 1);
}

void check_start() {
  fresh();
  g_pads[0] = "pad-a";
  g_pads[1] = "pad-b";
  refresh();
  player_seats().used("pad-a");
  CHECK(player_seats().start("pad-a", 0x01u) == Start::own);
  CHECK(player_seats().start("pad-b", 0x01u) == Start::ask);
  CHECK(player_seats().would_join("pad-b", 0x01u) == 1u);
  CHECK(nobodys("pad-b"));
  CHECK(player_seats().join(g_settings, "pad-b", 0x01u) == 1u);
  CHECK(player_seats().pads()[1] == 1);
  CHECK(saved_player("pad-b") == 1);
  CHECK(player_seats().start("pad-b", 0x01u) == Start::join);
  CHECK(player_seats().start("pad-b", 0x03u) == Start::own);
  g_pads[2] = "pad-c";
  refresh();
  CHECK(player_seats().go_on(g_settings, "pad-c"));
  CHECK(player_seats().pads()[0] == 2);
  CHECK(player_seats().plays_with_pad(0u));
}

/* The drawn controls are player 1's beside the pad they hold; the pad used
   takes over again. */
void check_touch() {
  fresh();
  g_drawn = 5;
  refresh();
  player_seats().touch(false);
  CHECK(player_seats().pads()[0] == 5);
  g_pads[0] = "pad-a";
  refresh();
  player_seats().used("pad-a");
  CHECK(player_seats().pads()[0] == 0);
  player_seats().touch(false);
  CHECK(player_seats().pads()[0] == 0);
  player_seats().touch(true);
  CHECK(player_seats().pads()[0] == 5);
  CHECK(plays("pad-a", 0u));
}

/* The control channel's pads are never anyone's until named, nor saved. */
void check_synthetic() {
  fresh();
  g_pads[4] = "made-up";
  g_synthetic = 4;
  refresh();
  CHECK(player_seats().pads()[0] == -1);
  CHECK(player_seats().assign_slot(4, 1u));
  refresh();
  CHECK(player_seats().pads()[1] == 4);
  CHECK(g_saves == 0);
  std::string why;
  CHECK(player_seats().step_keyboard(g_settings, 0u, 1, &why));
  CHECK(saved_player("made-up") == -1);
  CHECK(player_seats().clear_pad(1u));
  CHECK(player_seats().pads()[1] == -1);
}

/* With no keyboard, as on a phone, the saved set stays its player's. */
void check_no_keyboard() {
  fresh();
  g_keyboard = false;
  refresh();
  const auto keyboard = player_seats().device(0u, Kind::keyboard);
  CHECK(keyboard && !keyboard->connected);
  g_pads[0] = "pad-a";
  refresh();
  CHECK(player_seats().pads()[0] == 0);
}

} // namespace

namespace x2::config {
Settings *settings_store() { return &g_settings; }
int settings_store_save(char *why, int whyn) {
  if (g_disk_full) {
    std::snprintf(why, static_cast<std::size_t>(whyn), "disk full");
    return 0;
  }
  ++g_saves;
  return 1;
}
} // namespace x2::config
const char *dinput_pad_persistent_id(int pad) {
  return pad >= 0 && pad < DINPUT_PAD_MAX
             ? g_pads[static_cast<std::size_t>(pad)]
             : nullptr;
}
const char *dinput_pad_name(int pad) { return dinput_pad_persistent_id(pad); }
int dinput_pad_persistent_id_is_stable(int pad) { return pad != g_synthetic; }
int dinput_pad_for_joystick_id(unsigned int joystick) {
  return static_cast<int>(joystick) - 100;
}
int dinput_pad_virtual_slot(void) { return g_drawn; }
int dinput_system_keyboard_present(void) { return g_keyboard ? 1 : 0; }

int main() {
  check_arrival();
  check_unplugged();
  check_saved();
  check_older_files();
  check_step();
  check_player_one_keeps_one();
  check_start();
  check_touch();
  check_synthetic();
  check_no_keyboard();
  std::printf("test_player_seats: %d checks passed\n", g_checks);
  return 0;
}
