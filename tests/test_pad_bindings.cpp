/* A player's controller buttons: the console layout, trades that lose no
   action, their file, and the code of each SDL event. */
#include "pad_binding_rows.hpp"
#include "pad_event_code.hpp"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <set>

using namespace x2::input;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

constexpr unsigned kAttack = 4u, kSmash = 5u, kCallAllies = 11u;
constexpr std::uint32_t kA = 0x15u, kB = 0x16u, kLB = 0x19u, kLT = 5u;

static void trades_lose_no_action() {
  x2::config::PadProfile pad{};
  CHECK(pad_binding_code(pad, kAttack) == kA);
  CHECK(pad_binding_code(pad, kCallAllies) == 0u);
  /* A free button goes to an action without one and moves no other. */
  pad_binding_assign(pad, kCallAllies, kLB);
  CHECK(pad_binding_code(pad, kCallAllies) == kLB);
  CHECK(pad_binding_code(pad, kAttack) == kA);
  /* A taken one is traded. */
  pad_binding_assign(pad, kAttack, kB);
  CHECK(pad_binding_code(pad, kAttack) == kB);
  CHECK(pad_binding_code(pad, kSmash) == kA);
  std::multiset<std::uint32_t> used;
  for (const unsigned row : pad_binding_rows()) {
    const std::uint32_t code = pad_binding_code(pad, row);
    CHECK(code != 0u && used.count(code) == 0u);
    used.insert(code);
  }
  /* Its own button back, by the same trade, leaves nothing set. */
  pad_binding_restore(pad, kAttack);
  CHECK(pad_binding_code(pad, kSmash) == kB);
  CHECK(pad.set[kAttack] == 0u && pad.set[kSmash] == 0u);
}

static void a_layout_is_saved_with_its_player() {
  const char *path = X2_TEST_PAD_SETTINGS_PATH;
  std::remove(path);
  char why[256] = "";
  x2::config::Settings saved;
  settings_defaults(&saved);
  pad_binding_assign(saved.pad_profile[1], kCallAllies, kLB);
  CHECK(settings_save(&saved, path, why, sizeof why));
  x2::config::Settings loaded;
  CHECK(settings_load(&loaded, path, why, sizeof why));
  CHECK(pad_binding_code(loaded.pad_profile[1], kCallAllies) == kLB);
  CHECK(pad_binding_code(loaded.pad_profile[0], kCallAllies) == 0u);
  CHECK(pad_binding_code(loaded.pad_profile[1], kAttack) == kA);
}

static SDL_Event axis(SDL_GamepadAxis which, int value) {
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
  event.gaxis.axis = static_cast<std::uint8_t>(which);
  event.gaxis.value = static_cast<std::int16_t>(value);
  return event;
}

static void an_event_names_its_code() {
  SDL_Event press{};
  press.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  press.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
  CHECK(pad_event_code(press) == kLB);
  press.gbutton.button = SDL_GAMEPAD_BUTTON_GUIDE;
  CHECK(!pad_event_code(press));
  CHECK(!pad_event_code(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 8000)));
  CHECK(pad_event_code(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 30000)) == kLT);
  CHECK(pad_event_code(axis(SDL_GAMEPAD_AXIS_RIGHTY, -30000)) == 10u);
  CHECK(!pad_event_released(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 15000), kLT));
  CHECK(pad_event_released(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0), kLT));
  CHECK(!pad_event_released(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0), kLT));
}

int main() {
  trades_lose_no_action();
  a_layout_is_saved_with_its_player();
  an_event_names_its_code();
  std::puts("test_pad_bindings: passed");
}
