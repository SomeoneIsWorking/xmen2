#include "player_input.h"
#include "retail_front_end.hpp"

#include "../gpu/gpu_device.h"
#include "binding_capture.hpp"
#include "device_start.hpp"
#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "dinput_system.h"
#include "driven_menus.hpp"
#include "gameplay_control.h"
#include "input_binding_sets.h"
#include "input_bindings.h"
#include "pad_binding_rows.hpp"
#include "player_participation.h"
#include "player_seats.hpp"
#include "settings_store.h"
#include "x86rt.h"
#include "xbox_defaults.h"

#include <cstdint>
#include <stdio.h>
#include <string.h>
#include <utility>

typedef struct {
  uint32_t kind, code;
} Slot;
static Slot slots[INPUT_CONTROLLERS][x2::input::INPUT_BINDING_ROWS]
                 [INPUT_BINDING_SLOTS];
static x2::config::Settings settings;
static const char *pads[DINPUT_PAD_MAX];
static int controller_slots[DINPUT_PAD_MAX] = {-1, -1, -1, -1, -1, -1, -1, -1};
static unsigned participation_join;
static unsigned participation_leave;
static unsigned participation_active;
static unsigned participation_eligible;
/* What Start on a device led to (device_start.cpp), and what it was told. */
static std::uint8_t start_joins;
static x2::input::DeviceStartFrame start_frame;
static x2::native::PlayersInGame in_game;
static int playing_level;
static bool capturing;
static int checks;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "test_player_input:%d: %s failed\n", __LINE__, #c);      \
      return 1;                                                                \
    }                                                                          \
    checks++;                                                                  \
  } while (0)

namespace x2::config {
Settings *settings_store(void) { return &settings; }
int settings_store_save(char *, int) { return 1; }
} // namespace x2::config
void dinput_pad_refresh(void) {}
const char *dinput_pad_name(int pad) { return pads[pad]; }
int dinput_pad_for_persistent_id(const char *id) {
  int i;
  for (i = 0; i < DINPUT_PAD_MAX; i++)
    if (pads[i] && strcmp(pads[i], id) == 0)
      return i;
  return -1;
}
namespace x2::native {
int dinput8_controller_slot_for_host_pad(int pad) {
  return pad >= 0 && pad < DINPUT_PAD_MAX ? controller_slots[pad] : -1;
}
} // namespace x2::native
int dinput_pad_persistent_id_is_stable(int) { return 1; }
int dinput_pad_for_joystick_id(unsigned int) { return -1; }
int dinput_system_keyboard_present(void) { return 1; }
int x2_gameplay_control_active(unsigned long) { return playing_level; }
unsigned long gpu_frames_presented(void) { return 1; }
bool x2::input::binding_capture_active() { return capturing; }
std::uint8_t
x2::input::device_start_service(const CPU &, x2::config::Settings &,
                                const x2::input::DeviceStartFrame &frame) {
  start_frame = frame;
  return std::exchange(start_joins, std::uint8_t{0u});
}
const char *dinput_pad_persistent_id(int pad) { return pads[pad]; }
uint32_t input_bindings_object_at(uint32_t index, char *why, int whyn) {
  (void)why;
  (void)whyn;
  return index + 1u;
}
int input_bindings_read(uint32_t object, uint32_t row, uint32_t slot,
                        uint32_t *kind, uint32_t *code) {
  Slot *s = &slots[object - 1u][row][slot];
  *kind = s->kind;
  *code = s->code;
  return 1;
}
void input_bindings_write(CPU *, uint32_t object, uint32_t row, uint32_t slot,
                          uint32_t kind, uint32_t code) {
  slots[object - 1u][row][slot] = (Slot){kind, code};
}
/* The touch controls' pad, while they are drawn. */
static int virtual_slot = -1;
int dinput_pad_virtual_slot(void) { return virtual_slot; }
static uint32_t menu_up;
uint32_t x2::retail::FrontEnd::active_menu_object(const CPU &) {
  return menu_up;
}
/* Pad 1's right trigger, button 11. */
static int powers_held;
int dinput_pad_button_uncounted(int pad, int button) {
  return pad == 1 && button == 11 && powers_held;
}
typedef struct {
  uint32_t row, slot, kind, code;
} TestBindingWrite;

/* `id` plays for `player`, as the page would have it. */
static bool assign(const std::string &id, std::optional<unsigned> player) {
  std::string why;
  return x2::input::player_seats().assign(settings, id, player, &why);
}

static void write_test_set(uint32_t controller, void *context) {
  TestBindingWrite *write = static_cast<TestBindingWrite *>(context);
  slots[controller][write->row][write->slot] = (Slot){write->kind, write->code};
}

unsigned input_bindings_write_player(CPU *cpu, uint32_t player, uint32_t row,
                                     uint32_t slot, uint32_t kind,
                                     uint32_t code) {
  TestBindingWrite write = {row, slot, kind, code};
  (void)cpu;
  return x2::native::input_binding_sets_for_player(player, write_test_set,
                                                   &write);
}
namespace x2::native {

PlayersInGame player_participation_now(const CPU *) { return in_game; }

void player_participation_apply(CPU *cpu, uint8_t join, uint8_t leave) {
  (void)cpu;
  participation_join |= join;
  participation_leave |= leave;
  participation_active |= join;
  participation_active &= (unsigned)~leave;
}

void player_participation_enforce_eligibility(CPU *cpu, uint8_t eligible) {
  (void)cpu;
  participation_eligible = eligible;
  participation_active &= eligible;
}

} // namespace x2::native
int main(void) {
  CPU cpu = {0};
  unsigned player, row;
  for (player = 0; player < INPUT_PLAYERS; player++)
    for (row = 0; row < x2::input::INPUT_BINDING_ROWS; row++)
      slots[player][row][0] = (Slot){1, 20u + row};
  for (player = 0; player < INPUT_PLAYERS; player++)
    slots[player][17][0] = (Slot){1, 0x01};
  settings_defaults(&settings);
  pads[0] = "pad-a";
  pads[1] = "pad-b";
  controller_slots[0] = 0;
  controller_slots[1] = 1;
  settings.controller[0] = {.id = "pad-b", .player = 1};
  settings.controller[1] = {.id = "pad-a", .player = 2};
  settings.keyboard_player[2] = 3;
  settings.keyboard_profile[2].keyboard_set[4] = 1;
  settings.keyboard_profile[2].keyboard[4] = 77;
  x2::input::player_input_sync(&cpu);

  /* Assignment establishes eligibility, not participation. Only P1 is
     default-active; P2-P4 remain inactive until their Start edge. */
  CHECK(participation_join == 0x01u);
  CHECK(participation_leave == 0u);
  participation_join = participation_leave = 0;

  /* Each persistent controller identity resolves only for its owner. */
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].kind == 0);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].kind == 4);
  CHECK(slots[2][4][INPUT_BINDING_ALT_SLOT].kind == 3);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  CHECK(slots[2][8][INPUT_BINDING_ALT_SLOT].code == 0x20);
  CHECK(slots[0][4][0].kind == 1);
  CHECK(slots[1][4][0].kind == 0);
  CHECK(slots[3][4][0].kind == 1);
  CHECK(slots[3][4][0].code == 77);
  CHECK(!x2::input::player_input_uses_gamepad(0));
  CHECK(x2::input::player_input_resolved_pad(1) == 1);
  CHECK(x2::input::player_input_resolved_pad(2) == 0);

  /* Host inventory positions and retail controller-table slots are
     independent. An unresolved guest slot removes the binding; admission
     and later reordering must republish unchanged assignments. */
  controller_slots[1] = -1;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == 1);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].kind == 0);
  CHECK(!x2::input::player_input_uses_gamepad(1));
  CHECK(!x2::input::player_input_pad_is_active_source(1));
  controller_slots[1] = 0;
  controller_slots[0] = 1;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].kind == 3);
  CHECK(slots[2][4][INPUT_BINDING_ALT_SLOT].kind == 4);
  CHECK(x2::input::player_input_pad_is_active_source(1));
  CHECK(x2::input::player_input_pad_is_active_source(0));
  controller_slots[0] = 0;
  controller_slots[1] = 1;
  x2::input::player_input_sync(&cpu);

  /* The question on Start is told who is in the game and whether one can be
     joined; its answer joins the player once. */
  in_game = {.seats = 0x01u, .network = false};
  playing_level = 1;
  start_joins = 0x02u;
  x2::input::player_input_sync(&cpu);
  CHECK(start_frame.playing == 0x01u && start_frame.in_play);
  CHECK(!start_frame.taken);
  CHECK(participation_join == 0x02u);
  CHECK(participation_leave == 0u);
  participation_join = participation_leave = 0;
  in_game.network = true;
  capturing = true;
  x2::input::player_input_sync(&cpu);
  CHECK(!start_frame.in_play && start_frame.taken);
  CHECK(participation_join == 0u);
  in_game.network = false;
  capturing = false;
  menu_up = 1;
  x2::input::player_input_sync(&cpu);
  CHECK(!start_frame.in_play);
  menu_up = 0;

  /* The exact production publisher must carry each retail Pause input to
     every bank the game evaluates: master, working and menu. */
  for (row = 0; row < 3; row++) {
    static const unsigned bank[] = {0, 4, 12};
    CHECK(slots[bank[row] + 0][17][0].kind == 1);
    CHECK(slots[bank[row] + 0][17][0].code == 0x01);
    CHECK(slots[bank[row] + 1][17][INPUT_BINDING_ALT_SLOT].kind == 4);
    CHECK(slots[bank[row] + 1][17][INPUT_BINDING_ALT_SLOT].code == 0x1c);
    CHECK(slots[bank[row] + 2][17][INPUT_BINDING_ALT_SLOT].kind == 3);
    CHECK(slots[bank[row] + 2][17][INPUT_BINDING_ALT_SLOT].code == 0x1c);
  }

  /* A player's own button reaches the sets a fight reads, not the menus'.
   */
  x2::input::pad_binding_assign(settings.pad_profile[1], 4, 0x19);
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[4 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[12 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  CHECK(slots[2][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  /* With Use Powers held the powers are where they are drawn, and the
     player's own buttons come back after it. */
  powers_held = 1;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  powers_held = 0;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  /* So do the menus' buttons, which are read from the same set. */
  menu_up = 1;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[4 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  /* LB is the menus' "previous"; in a fight LT calls the allies, and the
     energy pack is on the button the player's own choice of LB gave up. */
  CHECK(slots[4 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[12 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0x19);
  menu_up = 0;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[4 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0x1f);
  CHECK(slots[4 + 1][9][INPUT_BINDING_ALT_SLOT].code == 0x15);
  CHECK(slots[4 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  settings.pad_profile[1] = {};
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);

  /* A keyboard given to player 1 swaps with the one they had, so the player
     it left keeps a device and stays eligible. */
  CHECK(assign("keyboard-3", 0u));
  x2::input::player_input_sync(&cpu);
  CHECK(slots[0][4][0].code == 77);
  CHECK(slots[3][4][0].code == 24u);
  CHECK(participation_leave == 0u);

  /* An unplugged pad leaves its player's buttons empty and the player in. */
  pads[1] = NULL;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].kind == 0);
  CHECK(slots[2][4][INPUT_BINDING_ALT_SLOT].kind == 3);
  CHECK(slots[0][4][0].kind == 1);
  CHECK(!x2::input::player_input_uses_gamepad(1));
  CHECK(participation_leave == 0u);
  pads[1] = "pad-b";
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == 1);

  /* A set of keys' own key for an action, else the game's. */
  CHECK(x2::input::player_input_key(settings, 2, 4) == 77u);
  CHECK(x2::input::player_input_key(settings, 0, 4) == 24u);

  /* Player 1's keyboard and controller play at once; the prompts follow the
     one used last. */
  CHECK(assign("pad-a", 0u));
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(0) == 0);
  CHECK(slots[0][4][0].kind == 1);
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].kind == 3);
  x2::input::player_seats().used("pad-a");
  CHECK(x2::input::player_input_uses_gamepad(0));
  x2::input::player_seats().used("keyboard-3");
  CHECK(!x2::input::player_input_uses_gamepad(0));

  /* The drawn controls press the console layout's own buttons, whatever the
     player chose for a controller. */
  x2::input::pad_binding_assign(settings.pad_profile[0], 4, 0x19);
  x2::input::player_input_sync(&cpu);
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  virtual_slot = 5;
  controller_slots[5] = 0;
  x2::input::player_seats().touch(true);
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(0) == 5);
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  x2::input::player_seats().used("pad-a");
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(0) == 0);

  /* A player whose device goes to nobody leaves the game. */
  CHECK(assign("pad-b", std::nullopt));
  x2::input::player_input_sync(&cpu);
  CHECK((participation_leave & 0x02u) != 0u);
  participation_join = participation_leave = 0;

  /* The game's own Players page may let in a player without a device: it is
     taken out again on every pass. */
  participation_active |= 0x02u;
  x2::input::player_input_sync(&cpu);
  CHECK((participation_eligible & 0x02u) == 0u);
  CHECK((participation_active & 0x02u) == 0u);
  CHECK(participation_leave == 0u);

  printf("test_player_input: %d checks passed\n", checks);
  return 0;
}
