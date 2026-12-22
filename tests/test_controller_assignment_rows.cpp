#include "controller_assignment_rows.hpp"
#include "dinput_pad_virtual.h"
#include "seat_devices.hpp"
#include "settings_store.h"
#include "transient_controller_assignment.h"

#include <cassert>
#include <cstdio>
#include <cstring>

static const char *pad_id[2];
static const char *pad_name[2];
static int pad_stable[2];
static const char *transient_id[4];
static int transient_pad[4] = {-1, -1, -1, -1};
static int checks;
#define CHECK(c)                                                               \
  do {                                                                         \
    assert(c);                                                                 \
    checks++;                                                                  \
  } while (0)

const char *dinput_pad_persistent_id(int pad) {
  return pad >= 0 && pad < 2 ? pad_id[pad] : nullptr;
}

const char *dinput_pad_name(int pad) {
  return pad >= 0 && pad < 2 ? pad_name[pad] : nullptr;
}

int dinput_pad_persistent_id_is_stable(int pad) {
  return pad >= 0 && pad < 2 && pad_stable[pad];
}

const char *x2::input::transient_controller_id(unsigned player) {
  return player < 4 ? transient_id[player] : nullptr;
}

int x2::input::transient_controller_resolve(unsigned player) {
  return player < 4 && transient_id[player] ? transient_pad[player] : -1;
}

int x2::input::transient_controller_has_assignment(unsigned player) {
  return player < 4 && transient_id[player];
}

int x2::input::transient_controller_player_for_pad(int pad) {
  for (unsigned player = 0; player < 4; player++)
    if (transient_id[player] && transient_pad[player] == pad)
      return (int)player;
  return -1;
}

int x2::input::transient_controller_assign(int, unsigned) { return 0; }
int x2::input::transient_controller_move(unsigned, unsigned) { return 0; }
void x2::input::transient_controller_clear_player(unsigned) {}
int x2::config::settings_store_save(char *, int) { return 1; }

/* The pads' joystick ids are their slots; the second is the port's own. */
int dinput_pad_for_joystick_id(unsigned int joystick) {
  return joystick < 2u ? static_cast<int>(joystick) : -1;
}
int dinput_pad_virtual_slot(void) { return 1; }

/* A seat takes the pad pressed for it and steps through the free keyboards. */
static void seats() {
  x2::config::Settings settings{};
  for (auto &assignment : settings.controller)
    assignment.player = x2::config::kSettingsUnassigned;
  for (auto &player : settings.keyboard_player)
    player = x2::config::kSettingsUnassigned;
  settings.keyboard_player[0] = 0;
  settings.keyboard_player[2] = 1;
  std::string why;
  CHECK(x2::input::take_seat_controller(settings, 0, 0, &why));
  CHECK(x2::input::seat_controller(settings, 0)->id == "stable-a");
  CHECK(!x2::input::take_seat_controller(settings, 0, 1, &why));
  CHECK(!x2::input::take_seat_controller(settings, 0, 7, &why));
  CHECK(x2::input::release_seat_controller(settings, 0, &why));
  CHECK(!x2::input::seat_controller(settings, 0));
  /* Keyboard 3 is player 2's, so player 1 goes 1, 2, 4, 1; None joins them
     once a controller is there to play with. */
  for (const int next : {1, 3, 0}) {
    CHECK(x2::input::step_seat_keyboard(settings, 0, 1, &why));
    CHECK(settings_player_keyboard(&settings, 0) == next);
    CHECK(settings_player_keyboard(&settings, 1) == 2);
  }
  CHECK(x2::input::take_seat_controller(settings, 0, 0, &why));
  CHECK(x2::input::step_seat_keyboard(settings, 0, -1, &why));
  CHECK(settings_player_keyboard(&settings, 0) == -1);
}

int main() {
  x2::config::Settings settings{};
  for (auto &assignment : settings.controller)
    assignment.player = x2::config::kSettingsUnassigned;
  std::strcpy(settings.controller[0].id, "stable-a");
  settings.controller[0].player = 1;
  transient_id[1] = "stable-a";
  transient_pad[1] = 0;

  pad_id[0] = "stable-a";
  pad_name[0] = "Generic USB Pad";
  pad_stable[0] = 1;
  pad_id[1] = "session-b";
  pad_name[1] = "Virtual Pad";
  pad_stable[1] = 0;

  auto rows = x2::input::controller_assignment_rows(settings);
  CHECK(rows.size() == 2);
  CHECK(rows[0].id == "stable-a");
  CHECK(rows[0].owner == 1);
  CHECK(rows[0].pad == 0);
  CHECK(rows[0].stable_identity);
  CHECK(rows[0].transient_assignment);
  CHECK(rows[0].name == "Generic USB Pad");
  CHECK(rows[1].id == "session-b");
  CHECK(rows[1].name == "Virtual Pad");
  CHECK(!rows[1].stable_identity);
  CHECK(!rows[1].transient_assignment);
  CHECK(rows[1].pad == 1);
  CHECK(rows[1].owner == -1);

  transient_id[1] = nullptr;
  seats();

  std::printf("test_controller_assignment_rows: %d checks passed\n", checks);
  return 0;
}
