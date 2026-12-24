#include "player_input.h"
#include "retail_front_end.hpp"

#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "input_binding_sets.h"
#include "input_bindings.h"
#include "pad_binding_rows.hpp"
#include "settings_store.h"
#include "touch_runtime.h"
#include "transient_controller_assignment.h"
#include "x86rt.h"
#include "xbox_defaults.h"

#include <stdio.h>
#include <string.h>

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
static int transient_pad[INPUT_PLAYERS] = {-2, -2, -2, -2};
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
/* Every test pad is real hardware. */
int dinput_pad_first_physical(const int claimed[DINPUT_PAD_MAX]) {
  int i;
  for (i = 0; i < DINPUT_PAD_MAX; i++)
    if (pads[i] && !claimed[i])
      return i;
  return -1;
}
namespace x2::native {
int dinput8_controller_slot_for_host_pad(int pad) {
  return pad >= 0 && pad < DINPUT_PAD_MAX ? controller_slots[pad] : -1;
}
} // namespace x2::native
int x2::input::transient_controller_has_assignment(unsigned player) {
  return player < INPUT_PLAYERS && transient_pad[player] != -2;
}
int x2::input::transient_controller_resolve(unsigned player) {
  if (!x2::input::transient_controller_has_assignment(player))
    return -1;
  const int pad = transient_pad[player];
  return pad >= 0 && pads[pad] ? pad : -1; /* bound to a pad that is here */
}
int x2::input::transient_controller_assign(int pad, unsigned player) {
  transient_pad[player] = pad;
  return 1;
}
int x2::input::transient_controller_assign_on_arrival(int pad,
                                                      unsigned player) {
  return x2::input::transient_controller_assign(pad, player);
}
int x2::input::transient_controller_player_for_pad(int pad) {
  for (unsigned player = 0; player < INPUT_PLAYERS; player++)
    if (transient_pad[player] == pad)
      return (int)player;
  return -1;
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
static int touch_active;
static int virtual_slot = -1;
int x2::input::touch_runtime_active(void) { return touch_active; }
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
  unsigned char keyboard_state[256] = {0};
  unsigned char gamepad_state[80] = {0};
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
  CHECK(settings_assign_controller(&settings, "pad-b", 1));
  CHECK(settings_assign_controller(&settings, "pad-a", 2));
  CHECK(settings_assign_keyboard(&settings, 2, 3));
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

  gamepad_state[48 + 7] = 0x80;
  x2::input::player_input_note_gamepad_state(1, gamepad_state,
                                             sizeof gamepad_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0x02u);
  CHECK(participation_leave == 0u);
  participation_join = participation_leave = 0;
  x2::input::player_input_note_gamepad_state(1, gamepad_state,
                                             sizeof gamepad_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0u);
  memset(gamepad_state, 0, sizeof gamepad_state);
  x2::input::player_input_note_gamepad_state(1, gamepad_state,
                                             sizeof gamepad_state);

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
     The drawn touch controls press the console's buttons, so a pad they feed
     keeps that layout. */
  x2::input::pad_binding_assign(settings.pad_profile[1], 4, 0x19);
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[4 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[12 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  CHECK(slots[2][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  touch_active = 1;
  virtual_slot = 1;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);
  touch_active = 0;
  virtual_slot = -1;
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
  /* LB is the menus' "previous", and nothing in a fight. */
  CHECK(slots[4 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0x19);
  CHECK(slots[12 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0x19);
  menu_up = 0;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[4 + 1][11][INPUT_BINDING_ALT_SLOT].code == 0);
  CHECK(slots[4 + 1][4][INPUT_BINDING_ALT_SLOT].code == 0x19);
  settings.pad_profile[1] = {};
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].code == 0x15);

  /* Moving a keyboard row swaps it with that player's prior keyboard row,
     so the player it left keeps a device and stays eligible. */
  CHECK(settings_assign_keyboard(&settings, 2, 0));
  x2::input::player_input_sync(&cpu);
  CHECK(slots[0][4][0].code == 77);
  CHECK(settings_player_keyboard(&settings, 3) == 0);
  CHECK(slots[3][4][0].code == 24u);
  CHECK(participation_leave == 0u);

  /* Disconnecting an assigned pad leaves its association reserved. */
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

  /* A shared physical Pause key is ambiguous: P1 pressing Escape must not
     accidentally join an eligible P4 profile. Giving P4 a distinct mapped
     Pause action then joins only P4, and a held key does not repeat it. */
  CHECK(settings_assign_keyboard(&settings, 0, 3));
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0u);
  keyboard_state[0x01] = 0x80;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0u);
  keyboard_state[0x01] = 0;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);
  settings.keyboard_profile[0].keyboard_set[17] = 1;
  settings.keyboard_profile[0].keyboard[17] = 0x1c;
  x2::input::player_input_sync(&cpu);
  keyboard_state[0x1c] = 0x80;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0x08u);
  participation_join = 0;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0u);
  keyboard_state[0x1c] = 0;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);

  /* Keyboard plus a specific controller is implicit hotswap. Both binding
     sources are published simultaneously; prompt mode follows activity. */
  CHECK(settings_assign_controller(&settings, "hot-pad", 0));
  pads[0] = "hot-pad";
  pads[1] = "pad-b";
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(0) == 0);
  CHECK(slots[0][4][0].kind == 1);
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].kind == 3);
  CHECK(!x2::input::player_input_uses_gamepad(0));
  x2::input::player_input_note_gamepad_activity(0);
  CHECK(x2::input::player_input_uses_gamepad(0));
  keyboard_state[77] = 0x80;
  x2::input::player_input_note_keyboard_state(keyboard_state,
                                              sizeof keyboard_state);
  CHECK(!x2::input::player_input_uses_gamepad(0));

  /* Disconnect waits for the same persistent identity. A different pad in
     the reused slot is not adopted; the exact identity resumes hotswap. */
  pads[0] = NULL;
  x2::input::player_input_sync(&cpu);
  CHECK(!x2::input::player_input_uses_gamepad(0));
  pads[0] = "other-pad";
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(0) == -1);
  pads[0] = "hot-pad";
  x2::input::player_input_sync(&cpu);
  CHECK(!x2::input::player_input_uses_gamepad(0));
  CHECK(x2::input::player_input_resolved_pad(0) == 0);

  /* Removing P2's assignment forces leave. The disconnected stable ID was
     reserved above and never roamed; None is a distinct policy state. */
  CHECK(settings_assign_controller(&settings, "pad-b",
                                   x2::config::kSettingsUnassigned));
  x2::input::player_input_sync(&cpu);
  CHECK(participation_leave == 0x02u);
  participation_leave = 0;

  /* A session-only assignment is immediately usable but is a runtime
     overlay, not persisted settings. It suppresses P2's persisted keyboard
     without destroying it and does not activate P2 by assignment alone. */
  CHECK(settings_assign_keyboard(&settings, 1, 1));
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][0].kind == 1);
  transient_pad[1] = 0;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == 0);
  CHECK(x2::input::player_input_resolved_pad(0) == -1);
  CHECK(settings_player_keyboard(&settings, 1) == 1);
  CHECK(slots[1][4][0].kind == 0);
  CHECK(participation_join == 0u);
  gamepad_state[48 + 7] = 0x80;
  x2::input::player_input_note_gamepad_state(0, gamepad_state,
                                             sizeof gamepad_state);
  x2::input::player_input_sync(&cpu);
  CHECK(participation_join == 0x02u);
  participation_join = 0;
  transient_pad[1] = -1;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == -1);
  CHECK(slots[1][4][0].kind == 0);
  CHECK(slots[1][4][INPUT_BINDING_ALT_SLOT].kind == 0);
  CHECK(participation_leave == 0u);
  transient_pad[1] = -2;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[1][4][0].kind == 1);
  CHECK(participation_leave == 0u);

  /* The unresolved transient also suppresses a live persisted pad rather
     than falling back to it. Clearing restores the persisted owner. */
  CHECK(settings_assign_controller(&settings, "pad-b", 1));
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == 1);
  transient_pad[1] = -1;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == -1);
  transient_pad[1] = -2;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(1) == 1);

  /* P1 alone keeps keyboard plus a transient controller simultaneously. */
  transient_pad[0] = 0;
  x2::input::player_input_sync(&cpu);
  CHECK(slots[0][4][0].kind == 1);
  CHECK(slots[0][4][INPUT_BINDING_ALT_SLOT].kind == 3);

  /* The retail Players page may change participation behind the host's
     transition policy. An unchanged None assignment is still enforced on
     every safe pump, without blindly requeueing a policy leave bit. */
  CHECK(settings_assign_controller(&settings, "pad-a",
                                   x2::config::kSettingsUnassigned));
  x2::input::player_input_sync(&cpu);
  participation_join = participation_leave = 0;
  participation_active |= 0x04u;
  x2::input::player_input_sync(&cpu);
  CHECK((participation_eligible & 0x04u) == 0u);
  CHECK((participation_active & 0x04u) == 0u);
  CHECK(participation_leave == 0u);

  /* A pad that arrives with no assignment naming it becomes a session
     assignment of the first player with no device at all (P3 here: P1 has
     a session pad, P2 pad-b, P4 a keyboard). It makes that player eligible
     but, like any P2-P4 device, does not join until Start. */
  pads[2] = "fresh-pad";
  controller_slots[2] = 2;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(2) == 2);
  CHECK(x2::input::player_input_resolved_pad(3) == -1);
  CHECK((participation_eligible & 0x04u) != 0u);
  CHECK(participation_join == 0u);
  /* Unplugged, the seat waits for that pad like any session assignment. */
  pads[2] = NULL;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(2) == -1);
  CHECK((participation_eligible & 0x04u) != 0u);
  /* Only an arrival assigns: a pad already present when its player gave it
     up (None) is not handed straight back. */
  pads[2] = "fresh-pad";
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(2) == 2);
  transient_pad[2] = -2;
  x2::input::player_input_sync(&cpu);
  CHECK(x2::input::player_input_resolved_pad(2) == -1);
  CHECK((participation_eligible & 0x04u) == 0u);
  pads[2] = NULL;
  x2::input::player_input_sync(&cpu);

  printf("test_player_input: %d checks passed\n", checks);
  return 0;
}
