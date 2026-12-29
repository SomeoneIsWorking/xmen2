/* The question Start asks on a device that plays for nobody
   (src/input/device_start.cpp), over the real seats and a popup that only
   remembers what it was told. */
#include "device_start.hpp"

#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "dinput_system.h"
#include "player_input.h"
#include "player_seats.hpp"
#include "popup_question.hpp"
#include "settings_store.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

using x2::input::DeviceStartFrame;
using x2::input::player_seats;

namespace {

constexpr int kA = 0;
constexpr int kB = 1;
constexpr int kStart = 7;
constexpr unsigned kEscape = 0x01u;
constexpr unsigned kEnter = 0x1cu;
constexpr std::uint32_t kCentred = 0xFFFFFFFFu;
constexpr std::uint32_t kDown = 18000u;

struct Pad {
  const char *id = nullptr;
  std::array<bool, DINPUT_PAD_BUTTONS> button{};
  std::uint32_t pov = kCentred;
};
struct Popup {
  bool up = false;
  int lit = 0;
  int chosen = -1;
  std::string title;
  std::vector<std::string> entries;
};

x2::config::Settings g_settings;
std::array<Pad, DINPUT_PAD_MAX> g_pads;
Popup g_popup;
CPU g_cpu{};
DeviceStartFrame g_frame{.playing = 0x01u, .in_play = true, .taken = false};
int g_checks = 0;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "test_device_start:%d: %s failed\n", __LINE__, #c); \
      std::exit(1);                                                            \
    }                                                                          \
    ++g_checks;                                                                \
  } while (0)

std::uint8_t frame() {
  player_seats().refresh(g_settings);
  return x2::input::device_start_service(g_cpu, g_settings, g_frame);
}

/* The keyboard with only `key` down, as the game then sees it. */
bool game_sees(unsigned key) {
  std::array<unsigned char, 256> state{};
  if (key != 0u) {
    state[key] = 0x80u;
  }
  x2::input::device_start_keyboard(state.data(), state.size());
  return state[key] != 0u;
}

std::uint8_t press(int pad, int button) {
  auto &held = g_pads[static_cast<std::size_t>(pad)]
                   .button[static_cast<std::size_t>(button)];
  held = true;
  const std::uint8_t joins = frame();
  held = false;
  return joins | frame();
}

void fresh() {
  g_popup = {};
  g_pads = {};
  g_frame = {.playing = 0x01u, .in_play = true, .taken = false};
  settings_defaults(&g_settings);
  player_seats().reset();
  g_pads[0].id = "pad-a";
  g_pads[1].id = "pad-b";
  game_sees(0u);
  frame();
}

int plays_for(int pad) {
  const auto pads = player_seats().pads();
  for (std::size_t player = 0; player < pads.size(); ++player) {
    if (pads[player] == pad) {
      return static_cast<int>(player);
    }
  }
  return -1;
}

void check_join() {
  fresh();
  CHECK(press(1, kStart) == 0u);
  CHECK(g_popup.up);
  CHECK(g_popup.title == "pad-b: who plays with it?");
  CHECK(g_popup.entries.size() == 3u);
  CHECK(g_popup.entries[0] == "Go on as Player 1");
  CHECK(g_popup.entries[1] == "Join as Player 2");
  /* Only the device that asked answers, and the game hears none. */
  CHECK(press(0, kA) == 0u);
  CHECK(g_popup.up);
  const std::array<unsigned char, 80> quiet{};
  CHECK(x2::input::device_start_withholds(0, quiet.data(), quiet.size()));
  CHECK(!game_sees(kEnter));
  g_pads[1].pov = kDown;
  frame();
  g_pads[1].pov = kCentred;
  frame();
  CHECK(g_popup.lit == 1);
  CHECK(press(1, kA) == 0x02u);
  CHECK(!g_popup.up);
  CHECK(plays_for(1) == 1);
  frame();
  CHECK(!x2::input::device_start_withholds(0, quiet.data(), quiet.size()));
  CHECK(game_sees(kEnter));
  /* In the game, Start is the game's own. */
  g_frame.playing = 0x03u;
  CHECK(press(1, kStart) == 0u);
  CHECK(!g_popup.up);
}

void check_go_on() {
  fresh();
  press(1, kStart);
  CHECK(press(1, kA) == 0u);
  CHECK(plays_for(1) == 0);
  CHECK(plays_for(0) == -1);
}

void check_cancel() {
  fresh();
  press(1, kStart);
  press(1, kB);
  CHECK(!g_popup.up);
  CHECK(plays_for(1) == -1);
  CHECK(plays_for(0) == 0);
}

/* A tap closes the popup by itself, on the entry it hit. */
void check_tap() {
  fresh();
  press(1, kStart);
  g_popup.lit = 1;
  x2::native::popup_question::close(CPU{});
  CHECK(frame() == 0x02u);
  CHECK(plays_for(1) == 1);
}

/* A pad with a player who is not in the game joins without a question. */
void check_own_seat() {
  fresh();
  std::string why;
  CHECK(player_seats().assign(g_settings, "pad-b", 2u, &why));
  CHECK(press(1, kStart) == 0x04u);
  CHECK(!g_popup.up);
}

/* Unplugged while it asks: nobody is left to answer. */
void check_unplugged() {
  fresh();
  press(1, kStart);
  CHECK(g_popup.up);
  g_pads[1].id = nullptr;
  frame();
  CHECK(!g_popup.up);
  CHECK(game_sees(kEnter));
}

/* Where nobody can join, a new pad's Start only takes an empty place. */
void check_menu() {
  fresh();
  g_frame.in_play = false;
  press(1, kStart);
  CHECK(!g_popup.up);
  CHECK(plays_for(1) == -1);
  g_pads[0].id = nullptr;
  frame();
  press(1, kStart);
  CHECK(!g_popup.up);
  CHECK(plays_for(1) == 0);
}

/* Player 1, back from the controller to the keyboard; then a second
   keyboard's player, by that keyboard's own Pause key. */
void check_keyboard() {
  fresh();
  press(0, kA);
  CHECK(!game_sees(kEscape));
  frame();
  CHECK(g_popup.up);
  CHECK(g_popup.title == "Keyboard: who plays with it?");
  game_sees(0u);
  frame();
  game_sees(kEnter);
  frame();
  CHECK(!g_popup.up);
  CHECK(!player_seats().plays_with_pad(0u));
  game_sees(0u);
  frame();
  CHECK(game_sees(kEscape));
  frame();
  CHECK(!g_popup.up);
}

} // namespace

namespace x2::config {
Settings *settings_store() { return &g_settings; }
int settings_store_save(char *, int) { return 1; }
} // namespace x2::config
namespace x2::input {
/* Escape pauses with every set, and nothing else is bound. */
std::uint32_t player_input_key(const x2::config::Settings &, unsigned,
                               unsigned row) {
  return row == 17u ? kEscape : 0u;
}
} // namespace x2::input
namespace x2::native::popup_question {
bool any_up(const CPU &) { return g_popup.up; }
bool open(const CPU &, std::string_view title,
          std::span<const std::string> entries) {
  g_popup = {.up = true,
             .lit = 0,
             .chosen = -1,
             .title = std::string(title),
             .entries = {entries.begin(), entries.end()}};
  return true;
}
int selected(const CPU &) { return g_popup.lit; }
void focus(const CPU &, int entry) { g_popup.lit = entry; }
/* As the game's: closing leaves nothing lit. */
void close(const CPU &) {
  g_popup.up = false;
  g_popup.chosen = std::exchange(g_popup.lit, -1);
}
int chosen() { return g_popup.chosen; }
} // namespace x2::native::popup_question
const char *dinput_pad_persistent_id(int pad) {
  return g_pads[static_cast<std::size_t>(pad)].id;
}
const char *dinput_pad_name(int pad) { return dinput_pad_persistent_id(pad); }
int dinput_pad_persistent_id_is_stable(int) { return 1; }
int dinput_pad_for_persistent_id(const char *id) {
  for (int pad = 0; pad < DINPUT_PAD_MAX; ++pad) {
    const char *here = dinput_pad_persistent_id(pad);
    if (here != nullptr && std::string(here) == id) {
      return pad;
    }
  }
  return -1;
}
int dinput_pad_for_joystick_id(unsigned int) { return -1; }
int dinput_pad_virtual_slot(void) { return -1; }
int dinput_system_keyboard_present(void) { return 1; }
void dinput_pad_refresh_state(void) {}
int dinput_pad_button_uncounted(int pad, int button) {
  return g_pads[static_cast<std::size_t>(pad)]
                 .button[static_cast<std::size_t>(button)]
             ? 1
             : 0;
}
std::int32_t dinput_pad_axis_uncounted(int, int, std::int32_t, std::int32_t) {
  return 0;
}
std::uint32_t dinput_pad_pov_uncounted(int pad) {
  return g_pads[static_cast<std::size_t>(pad)].pov;
}

int main() {
  check_join();
  check_go_on();
  check_cancel();
  check_tap();
  check_own_seat();
  check_unplugged();
  check_menu();
  check_keyboard();
  std::printf("test_device_start: %d checks passed\n", g_checks);
  return 0;
}
