#include "load_game_menu_runtime.h"
#include "kept_state.h"
#include "x2_log.h"

#include "exact_save_load.h"
#include "guest_heap.h"
#include "guest_memory.h"
#include "guest_modules.h"
#include "load_game_menu_policy.h"
#include "popup_dialog.hpp"
#include "save_catalog.h"
#include "save_directory.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace x2::native {

namespace {

enum {
  FN_INPUT_MANAGER = 0x001d8920u,
  FN_UPDATE_DIALOG_ORIGIN = 0x001e9c90u,
  FN_SCRIPT_ARGUMENT = 0x000d5830u,
  SAVE_MODE_LOAD = 3u,
  MANAGER_SAVE_COUNT = 0xccu,
  MANAGER_MODE = 0xd4u,
  MANAGER_SELECTION = 0xddu,
  MANAGER_METADATA = 0xe4u,
  METADATA_STRIDE = 0xa8u,
  METADATA_EMPTY = 0xa4u,
  FIRST_AUTOSAVE_SCRIPT_SLOT = 10u
};

typedef struct {
  char text[popup::kEntryBytes];
  char primary[popup::kEntryBytes];
  char secondary[popup::kEntryBytes];
  unsigned primary_bit;
  unsigned secondary_bit;
  unsigned selectable_bit;
} ResidentRow;

static uint32_t g_exe;
static uint32_t g_ui;
static uint32_t g_page;
static uint32_t g_manager;
static x2::save::SaveCandidate g_autosaves[x2::save::kAutosaveSlots];
static unsigned g_autosave_count;
static uint32_t g_autosave_metadata[x2::save::kAutosaveSlots];
static ResidentRow g_rows[x2::save::kLoadGameMaxEntries];
static x2::save::LoadGameMenuPlan g_plan;
static x2::save::LoadGameMenuWindow g_window;
static unsigned g_refreshes;
static unsigned g_manual_choices;
static unsigned g_autosave_choices;
static int g_active;
static int g_last_manager_selection = -1;
static char g_selected_leaf[32];
X2_KEEP(g_exe, g_ui, g_page, g_manager, g_autosaves, g_autosave_count,
        g_autosave_metadata, g_rows, g_plan, g_window, g_active,
        g_last_manager_selection, g_selected_leaf);

static uint32_t dialog_page(uint32_t ui) {
  if (!ui)
    return 0u;
  return ui + popup::page_offset((int32_t)RD32(ui + popup::kCurrentPage));
}

static int row_bit(uint32_t page, uint32_t offset, unsigned row) {
  return (RD32(page + offset) & (1u << row)) != 0u;
}

static void capture_row(uint32_t page, unsigned resident, ResidentRow *row) {
  memcpy(row->text,
         guest_memory_pointer(page + popup::kEntries +
                              resident * popup::kEntryBytes),
         popup::kEntryBytes);
  memcpy(row->primary,
         guest_memory_pointer(page + popup::kScripts +
                              resident * popup::kEntryBytes),
         popup::kEntryBytes);
  memcpy(row->secondary,
         guest_memory_pointer(page + popup::kSecondScripts +
                              resident * popup::kEntryBytes),
         popup::kEntryBytes);
  row->primary_bit = row_bit(page, popup::kScriptBits, resident);
  row->secondary_bit = row_bit(page, popup::kSecondScriptBits, resident);
  row->selectable_bit = row_bit(page, popup::kEnabledBits, resident);
}

static void copy_row_to_guest(uint32_t page, unsigned resident,
                              const ResidentRow *row) {
  memcpy(guest_memory_pointer(page + popup::kEntries +
                              resident * popup::kEntryBytes),
         row->text, popup::kEntryBytes);
  memcpy(guest_memory_pointer(page + popup::kScripts +
                              resident * popup::kEntryBytes),
         row->primary, popup::kEntryBytes);
  memcpy(guest_memory_pointer(page + popup::kSecondScripts +
                              resident * popup::kEntryBytes),
         row->secondary, popup::kEntryBytes);
}

static void clear_row(uint32_t page, unsigned resident) {
  memset(guest_memory_pointer(page + popup::kEntries +
                              resident * popup::kEntryBytes),
         0, popup::kEntryBytes);
  memset(guest_memory_pointer(page + popup::kScripts +
                              resident * popup::kEntryBytes),
         0, popup::kEntryBytes);
  memset(guest_memory_pointer(page + popup::kSecondScripts +
                              resident * popup::kEntryBytes),
         0, popup::kEntryBytes);
}

static void update_selected_leaf(void) {
  const x2::save::LoadGameEntry *entry;

  g_selected_leaf[0] = 0;
  if (!g_active || g_window.selected >= g_plan.count)
    return;
  entry = &g_plan.entries[g_window.selected];
  if (entry->kind == x2::save::LoadGameEntryKind::Autosave)
    snprintf(g_selected_leaf, sizeof g_selected_leaf, "%s",
             g_autosaves[entry->autosave].leaf);
  else
    snprintf(g_selected_leaf, sizeof g_selected_leaf, "saveslot%u.save",
             entry->manual_slot);
}

static void refresh_projection(void) {
  uint32_t primary_bits = 0u;
  uint32_t secondary_bits = 0u;
  uint32_t selectable_bits = 0u;
  size_t count;
  size_t focus;
  unsigned resident;

  if (!g_active || !g_page)
    return;
  count = x2::save::load_game_menu_window_count(&g_plan, &g_window);
  focus = x2::save::load_game_menu_window_focus(&g_plan, &g_window);
  if (count > g_window.rows || focus >= count) {
    g_active = 0;
    return;
  }
  for (resident = 0u; resident < x2::save::kLoadGameResidentRows; resident++) {
    x2::save::LoadGameEntry entry;
    const ResidentRow *row;

    if (resident >= count) {
      clear_row(g_page, resident);
      continue;
    }
    if (!x2::save::load_game_menu_window_entry(&g_plan, &g_window, resident,
                                               &entry)) {
      g_active = 0;
      return;
    }
    row = &g_rows[g_window.first + resident];
    copy_row_to_guest(g_page, resident, row);
    if (row->primary_bit)
      primary_bits |= 1u << resident;
    if (row->secondary_bit)
      secondary_bits |= 1u << resident;
    if (row->selectable_bit)
      selectable_bits |= 1u << resident;
  }
  WR32(g_page + popup::kScriptBits, primary_bits);
  WR32(g_page + popup::kSecondScriptBits, secondary_bits);
  WR32(g_page + popup::kEnabledBits, selectable_bits);
  WR8(g_page + popup::kEntryCount, (uint8_t)count);
  WR8(g_page + popup::kVisible, (uint8_t)g_window.rows);
  WR8(g_page + popup::kFirstShown, 0u);
  WR8(g_page + popup::kSelected, (uint8_t)focus);
  g_refreshes++;
  update_selected_leaf();
}

static uint16_t manual_present_mask(uint32_t manager) {
  uint16_t mask = 0u;
  unsigned slot;

  for (slot = 0u; slot < x2::save::kLoadGameManualSlots; slot++) {
    uint32_t metadata = manager + MANAGER_METADATA + slot * METADATA_STRIDE;
    /* EMPTY alone controls residency. Header failure at +0xa5 still
       produces retail's saveloadChooseCorrupt() row, which is captured
       and projected unchanged with the other manual-slot rows. */
    if (RD8(metadata + METADATA_EMPTY) == 0u)
      mask |= (uint16_t)(1u << slot);
  }
  return mask;
}

static void make_autosave_row(ResidentRow *row, unsigned autosave) {
  const uint32_t metadata = g_autosave_metadata[autosave];
  char description[96];
  size_t length = 0u;

  memset(row, 0, sizeof *row);
  while (length + 1u < sizeof description && RD8(metadata + (uint32_t)length)) {
    description[length] = (char)RD8(metadata + (uint32_t)length);
    length++;
  }
  description[length] = 0;
  if (length)
    snprintf(row->text, sizeof row->text, "AUTOSAVE %u - %s", autosave + 1u,
             description);
  else
    snprintf(row->text, sizeof row->text, "AUTOSAVE %u", autosave + 1u);
  snprintf(row->primary, sizeof row->primary, "saveloadChooseFile(%u)",
           FIRST_AUTOSAVE_SCRIPT_SLOT + autosave);
  row->primary_bit = 1u;
  row->selectable_bit = 1u;
}

/* The present autosaves, newest first, whose headers read back. */
static unsigned read_autosaves(const CPU *source) {
  x2::save::SaveCandidate present[x2::save::kAutosaveSlots];
  const char *directory = x2::save::retail_save_directory();
  int count =
      directory ? x2::save::save_catalog_autosaves(directory, present) : -1;
  unsigned readable = 0u;

  for (int at = 0; at < count; at++) {
    if (!g_autosave_metadata[readable])
      g_autosave_metadata[readable] = guest_malloc(METADATA_STRIDE);
    if (!g_autosave_metadata[readable] ||
        !x2::native::exact_save_load_read_header(
            source, g_exe, present[at].leaf, g_autosave_metadata[readable]))
      continue;
    g_autosaves[readable++] = present[at];
  }
  return readable;
}

static void activate_projection(const CPU *source, uint32_t manager) {
  uint16_t mask;
  size_t manual_count;
  size_t logical;
  unsigned retail_count;

  g_active = 0;
  g_selected_leaf[0] = 0;
  g_exe = x2::native::guest_exe_base();
  if (!g_exe || RD32(manager + MANAGER_MODE) != SAVE_MODE_LOAD)
    return;
  g_ui = RD32(g_exe + popup::kSingletonRva);
  g_page = dialog_page(g_ui);
  if (!g_ui || !g_page)
    return;
  g_autosave_count = read_autosaves(source);
  if (!g_autosave_count)
    return;

  mask = manual_present_mask(manager);
  x2::save::load_game_menu_plan(mask, g_autosave_count, &g_plan);
  manual_count = g_plan.count - g_autosave_count;
  retail_count = RD8(g_page + popup::kEntryCount);
  if (manual_count && retail_count != manual_count)
    return;
  memset(g_rows, 0, sizeof g_rows);
  for (logical = 0u; logical < manual_count; logical++)
    capture_row(g_page, (unsigned)logical, &g_rows[logical]);
  for (logical = 0u; logical < g_autosave_count; logical++)
    make_autosave_row(&g_rows[manual_count + logical], (unsigned)logical);
  x2::save::load_game_menu_window_init(&g_plan, &g_window,
                                       RD8(g_page + popup::kVisible));
  g_manager = manager;
  g_active = 1;
  refresh_projection();
}

/* The page still holds the projected rows: the game reuses it for the
   result popup that follows a load. */
static int projection_is_current(uint32_t ui) {
  return g_active && ui == g_ui && dialog_page(ui) == g_page && g_manager &&
         RD32(g_manager + MANAGER_MODE) == SAVE_MODE_LOAD &&
         RD8(g_page + popup::kEntryCount) ==
             x2::save::load_game_menu_window_count(&g_plan, &g_window);
}

static int poll_navigation_delta(const CPU *source, uint32_t ui, int *delta) {
  CPU call = *source;
  uint32_t input;
  uint32_t sample;
  uint32_t target;

  call.reg[kX86pEsp] -= 4u;
  sample = call.reg[kX86pEsp];
  WR32(sample, ui & 0xfffc0000u);
  x86_guest_call_args(&call, g_exe + FN_INPUT_MANAGER, 0u);
  input = call.reg[kX86pEax];
  if (!input)
    return 0;
  target = RD32(RD32(input) + 0x1f8u);
  if (!target)
    return 0;
  call.reg[kX86pEsp] -= 4u;
  WR32(call.reg[kX86pEsp], 0u);
  call.reg[kX86pEsp] -= 4u;
  WR32(call.reg[kX86pEsp], sample);
  call.reg[kX86pEcx] = input;
  x86_guest_call_args(&call, target, 8u);
  *delta = (int)(int8_t)RD8(sample + 1u);
  return 1;
}

static void update_origin_and_play_focus_sound(const CPU *source, uint32_t ui) {
  CPU call = *source;
  uint32_t input;
  uint32_t target;

  call.reg[kX86pEcx] = ui;
  x86_guest_call_args(&call, g_exe + FN_UPDATE_DIALOG_ORIGIN, 0u);
  call = *source;
  x86_guest_call_args(&call, g_exe + FN_INPUT_MANAGER, 0u);
  input = call.reg[kX86pEax];
  if (!input)
    return;
  target = RD32(RD32(input) + 0xe8u);
  if (!target)
    return;
  call.reg[kX86pEsp] -= 4u;
  WR32(call.reg[kX86pEsp], 0u);
  call.reg[kX86pEcx] = input;
  x86_guest_call_args(&call, target, 4u);
}

static int script_integer_argument(const CPU *source, int *value) {
  CPU call = *source;
  uint32_t argument;
  uint32_t target;

  call.reg[kX86pEcx] = RD32(source->reg[kX86pEsp] + 4u);
  call.reg[kX86pEsp] -= 4u;
  WR32(call.reg[kX86pEsp], 0u);
  x86_guest_call_args(&call, g_exe + FN_SCRIPT_ARGUMENT, 4u);
  argument = call.reg[kX86pEax];
  if (!argument)
    return 0;
  target = RD32(RD32(argument) + 0x10u);
  if (!target)
    return 0;
  call.reg[kX86pEcx] = argument;
  x86_guest_call_args(&call, target, 0u);
  *value = (int)call.reg[kX86pEax];
  return 1;
}

/* State 0x11 refuses Load with EMSG_NO_DATA while the retail save count,
   saveslot*.save only, is zero; the autosaves count too. */
static void x2_override_004b0800(CPU *C) {
  uint32_t manager = C->reg[kX86pEcx];
  const char *directory = x2::save::retail_save_directory();
  x2::save::SaveCandidate present[x2::save::kAutosaveSlots];
  int autosaves;

  if (RD32(manager + MANAGER_MODE) == SAVE_MODE_LOAD && directory) {
    autosaves = x2::save::save_catalog_autosaves(directory, present);
    if (autosaves > 0)
      WR32(manager + MANAGER_SAVE_COUNT,
           RD32(manager + MANAGER_SAVE_COUNT) + (uint32_t)autosaves);
  }
  x86_guest_body(C, "XMen2.exe", 0x004b0800u);
}

static void x2_override_004b0d20(CPU *C) {
  uint32_t manager = C->reg[kX86pEcx];

  x86_guest_body(C, "XMen2.exe", 0x004b0d20u);
  activate_projection(C, manager);
}

static void x2_override_005e9d30(CPU *C) {
  uint32_t ui = C->reg[kX86pEcx];
  size_t resident_focus;
  int delta;

  if (!projection_is_current(ui)) {
    x86_guest_body(C, "XMen2.exe", 0x005e9d30u);
    return;
  }
  resident_focus = RD8(g_page + popup::kSelected);
  if (x2::save::load_game_menu_window_select(&g_plan, &g_window,
                                             resident_focus))
    update_selected_leaf();
  if (poll_navigation_delta(C, ui, &delta) && delta &&
      x2::save::load_game_menu_window_move(&g_plan, &g_window, delta)) {
    refresh_projection();
    update_origin_and_play_focus_sound(C, ui);
  }
  C->reg[kX86pEsp] += 4u;
}

static void x2_override_0049f010(CPU *C) {
  int selection;

  if (!g_active || !script_integer_argument(C, &selection) ||
      selection < (int)FIRST_AUTOSAVE_SCRIPT_SLOT ||
      selection >= (int)(FIRST_AUTOSAVE_SCRIPT_SLOT + g_autosave_count)) {
    x86_guest_body(C, "XMen2.exe", 0x0049f010u);
    if (g_active && g_manager) {
      g_manual_choices++;
      g_last_manager_selection =
          (int)(int8_t)RD8(g_manager + MANAGER_SELECTION);
    }
    return;
  }
  if (x2::native::exact_save_load_start(
          C, g_exe, g_autosaves[selection - FIRST_AUTOSAVE_SCRIPT_SLOT].leaf,
          0u, x2::native::ExactSaveLoadOwner::Menu, NULL)) {
    g_autosave_choices++;
    g_last_manager_selection = (int)(int8_t)RD8(g_manager + MANAGER_SELECTION);
  } else {
    x2_log_error("load-menu: exact autosave transaction refused; "
                 "the retail manager state was not changed\n");
  }
  C->reg[kX86pEax] = 0u;
  C->reg[kX86pEsp] += 4u;
}

} // namespace

std::optional<LoadGameMenuList> load_game_menu_list(uint32_t popup) {
  if (!projection_is_current(popup))
    return std::nullopt;
  return LoadGameMenuList{g_plan.count, g_window.first};
}

void load_game_menu_show(size_t first, size_t rows) {
  if (g_active &&
      x2::save::load_game_menu_window_show(&g_plan, &g_window, first, rows)) {
    refresh_projection();
  }
}

size_t load_game_menu_runtime_report(char *out, size_t capacity) {
  int written;
  long selected = g_active && g_window.selected < g_plan.count
                      ? (long)g_window.selected
                      : -1l;
  size_t resident =
      g_active ? x2::save::load_game_menu_window_count(&g_plan, &g_window) : 0u;

  if (!out || !capacity)
    return 0u;
  written = snprintf(
      out, capacity,
      "load-menu logical=%zu resident=%zu first=%zu selected=%ld leaf=%s "
      "manager-selected=%d refresh=%u manual=%u autosave=%u\n",
      g_active ? g_plan.count : 0u, resident, g_active ? g_window.first : 0u,
      selected, g_selected_leaf[0] ? g_selected_leaf : "none",
      g_last_manager_selection, g_refreshes, g_manual_choices,
      g_autosave_choices);
  if (written < 0 || (size_t)written >= capacity)
    return 0u;
  return (size_t)written;
}

namespace {

__attribute__((constructor)) static void x2_load_game_menu_register(void) {
  x86_register_override("XMen2.exe", 0x004b0800u, x2_override_004b0800);
  x86_register_override("XMen2.exe", 0x004b0d20u, x2_override_004b0d20);
  x86_register_override("XMen2.exe", 0x005e9d30u, x2_override_005e9d30);
  x86_register_override("XMen2.exe", 0x0049f010u, x2_override_0049f010);
}

} // namespace

} // namespace x2::native
