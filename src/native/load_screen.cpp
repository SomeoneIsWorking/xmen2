#include "load_screen.h"
#include "kept_state.h"

#include "boot_mode_runtime.h"
#include "mod_session.hpp"
#include "start_cover.h"

#include "gpu_device.h"
#include "host_files.h"
#include "load_progress.h"
#include "settings_store.h"
#include "x2_log.h"

#include <chrono>
#include <lucent/cvar_c.h>
#include <thread>

namespace x2::native {
namespace {

using presentation::LoadProgress;

/* Often enough to look alive, rarely enough that no present waits for the
   display. */
constexpr double kPresentEvery = 0.1;

LoadProgress progress;
/* Presenting and loading are both the game's main thread; a file another
   thread opens is not counted. */
std::thread::id game_thread;
double presented_at;
bool presented_any;
bool cover_lifted;
unsigned bars_presented;

double now() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

void load_screen_start_begin(const char *config_directory) {
  host_files_keep_records_in(
      (std::string(config_directory) + "/loads").c_str());
  host_files_load_begin("start");
}

void load_screen_frame_presented(void) {
  presented_at = now();
  if (!cover_lifted) {
    cover_lifted = true;
    start_cover_lift();
  }
  if (presented_any)
    return;
  presented_any = true;
  game_thread = std::this_thread::get_id();
  if (boot_mode_runtime_mode(config::settings_store()->boot_mode) !=
      config::BootMode::Normal)
    progress.begin(LoadProgress::Kind::Start, presented_at);
}

/* A game that goes on has loaded already. */
static void loaded_state(kept::Stream &stream) {
  if (!stream.loading())
    return;
  presented_any = true;
  game_thread = std::this_thread::get_id();
}
X2_KEEP_BY(loaded_state);

void load_screen_level_begin(const char *map) {
  x2::mods::mods_level_loads();
  host_files_load_begin(map);
  progress.begin(LoadProgress::Kind::Level, now());
}

void load_screen_level_end(void) {
  const HostTreeCost cost = host_files_tree_cost();
  host_files_load_end();
  if (!progress.running())
    return;
  x2_log_info("loading: %u file(s) in %.1f s, %u picture(s) with the bar.\n",
              progress.files(), progress.seconds(now()), bars_presented);
  bars_presented = 0;
  if (cost.opens)
    x2_log_info("loading: the game folder so far: %u open(s) in %.1f s, %u "
                "listing(s) of %zu name(s) in %.1f s, looking up in %.1f s.\n",
                cost.opens, cost.open_seconds, cost.listings, cost.listed_names,
                cost.list_seconds, cost.stat_seconds);
  progress.end();
}

void load_screen_file_opened(void) {
  if (!progress.running() || std::this_thread::get_id() != game_thread)
    return;
  static const long slow_us =
      static_cast<long>(lucent_cvar_number("loading.slow_us", 0));
  if (slow_us > 0)
    std::this_thread::sleep_for(std::chrono::microseconds(slow_us));
  const double at = now();
  progress.file_opened(at);
#ifndef __EMSCRIPTEN__ /* a page shows nothing until its thread yields */
  if (at - presented_at < kPresentEvery || !progress.shown(at) ||
      gpu_frame_in_progress())
    return;
  /* Also when no picture could be had: a hidden window is not asked again for
     every file. */
  presented_at = at;
  if (gpu_frame_repeat())
    bars_presented++;
#endif
}

std::optional<float> load_screen_progress(void) {
  return progress.shown(now());
}

} // namespace x2::native
