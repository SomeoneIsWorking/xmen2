#include "boot_mode_runtime.h"
#include "kept_state.h"

#include "save_catalog.h"

#include <optional>
#include <string.h>

namespace x2::native {

namespace {

BootModeDecision g_decision;

x2::save::SaveCandidate g_latest;

int g_ready;

int g_continue_pending;

X2_KEEP(g_ready, g_decision, g_latest, g_continue_pending);

int g_catalog_failed;

std::optional<x2::config::BootMode> g_asked;

} // namespace

const BootModeDecision *
boot_mode_runtime_prepare(x2::config::BootMode requested,
                          const char *retail_save_directory) {
  int latest_available = 0;
  if (g_ready)
    return &g_decision;
  memset(&g_latest, 0, sizeof g_latest);
  if (requested == x2::config::BootMode::Continue) {
    int result = -1;
    if (retail_save_directory)
      result = x2::save::save_catalog_latest(retail_save_directory, &g_latest);
    latest_available = result == 1;
    g_catalog_failed = result < 0;
  }
  g_decision = boot_mode_decide(requested, latest_available);
  g_continue_pending = g_decision.effective == x2::config::BootMode::Continue;
  g_ready = 1;
  return &g_decision;
}

x2::config::BootMode boot_mode_runtime_mode(x2::config::BootMode setting) {
  return g_asked.value_or(setting);
}

void boot_mode_runtime_ask(x2::config::BootMode mode) {
  if (!g_ready)
    g_asked = mode;
}

int boot_mode_runtime_catalog_failed(void) { return g_catalog_failed; }

const char *boot_mode_runtime_continue_leaf(void) {
  return g_continue_pending ? g_latest.leaf : NULL;
}

void boot_mode_runtime_continue_started(void) { g_continue_pending = 0; }

} // namespace x2::native
