#include "bug_report_session.hpp"

#include "../config/config_directory.h"
#include "../config/settings_store.h"
#include "../gpu/gpu_capture.h"
#include "../gpu/gpu_device.h"
#include "../input/input_record.h"
#include "../native/control_party_route.hpp"
#include "../native/control_png.h"
#include "../native/guest_clock.h"
#include "../native/win_path.h"
#include "../native/x2_log.h"
#include "../save/save_directory.h"
#include "../ui/rmlui_ui.h"
#include "last_seconds.hpp"
#include "run_log.hpp"

#include <SDL3/SDL.h>
#include <bug_report/form.h>
#include <lucent/privacy.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace x2::diagnostics {
namespace {

using lucent::bug_report::AttachmentRole;
using lucent::bug_report::Draft;

constexpr char kApplication[] = "xmen2";
constexpr char kScreenFile[] = "screen.png";
constexpr char kSettingsFile[] = "x2native.conf";
/* A form that has not loaded after this many held frames is given up on, so
   a broken overlay cannot hold the game forever. */
constexpr int kFormLoadFrames = 300;

bool attach_copy(Draft &draft, const std::filesystem::path &source,
                 std::string_view name, AttachmentRole role,
                 std::string_view label) {
  std::string error;
  const std::optional<std::filesystem::path> target =
      draft.path_for(name, error);
  if (!target) {
    x2_log_error("bug report: no place for %.*s: %s\n", (int)name.size(),
                 name.data(), error.c_str());
    return false;
  }
  std::error_code copied;
  std::filesystem::copy_file(source, *target,
                             std::filesystem::copy_options::overwrite_existing,
                             copied);
  if (copied) {
    x2_log_error("bug report: could not copy %s: %s\n", source.string().c_str(),
                 copied.message().c_str());
    return false;
  }
  if (!draft.attach(name, role, label, error)) {
    x2_log_error("bug report: could not attach %.*s: %s\n", (int)name.size(),
                 name.data(), error.c_str());
    return false;
  }
  return true;
}

/* A text file on its way out, without who uses this computer. */
bool attach_text(Draft &draft, const std::filesystem::path &source,
                 std::string_view name, AttachmentRole role,
                 std::string_view label) {
  std::ifstream read(source, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(read)),
                         std::istreambuf_iterator<char>());
  std::string error;
  const std::optional<std::filesystem::path> target =
      draft.path_for(name, error);
  if (read && target) {
    std::ofstream write(*target, std::ios::binary);
    write << lucent::privacy::anonymise(text);
    if (write.flush() && draft.attach(name, role, label, error)) {
      return true;
    }
  }
  x2_log_error("bug report: %s does not go along: %s\n",
               std::string(name).c_str(), error.c_str());
  return false;
}

/* The save the game wrote last: what a replay continues from. */
std::optional<std::filesystem::path> newest_save() {
  const char *directory = x2::save::retail_save_directory();
  if (!directory)
    return std::nullopt;
  std::error_code listed;
  std::optional<std::filesystem::path> newest;
  std::filesystem::file_time_type newest_time{};
  for (const auto &entry :
       std::filesystem::directory_iterator(directory, listed)) {
    std::error_code checked;
    if (!entry.is_regular_file(checked) || entry.path().extension() != ".save")
      continue;
    const auto written = entry.last_write_time(checked);
    if (!checked && (!newest || written > newest_time)) {
      newest = entry.path();
      newest_time = written;
    }
  }
  return newest;
}

} // namespace

void BugReportSession::request() {
  std::lock_guard<std::mutex> held(lock_);
  if (state_ == State::Idle)
    state_ = State::Requested;
}

void BugReportSession::post_text(lucent::bug_report::PlayerText text) {
  std::lock_guard<std::mutex> held(lock_);
  posted_text_ = std::move(text);
}

void BugReportSession::post_save() {
  std::lock_guard<std::mutex> held(lock_);
  posted_save_ = true;
}

void BugReportSession::post_cancel() {
  std::lock_guard<std::mutex> held(lock_);
  posted_cancel_ = true;
}

void BugReportSession::post_close() {
  std::lock_guard<std::mutex> held(lock_);
  posted_close_ = true;
}

BugReportSession::Status BugReportSession::status() {
  std::lock_guard<std::mutex> held(lock_);
  Status status;
  switch (state_) {
  case State::Idle:
    status.state = "idle";
    break;
  case State::Requested:
  case State::Capturing:
    status.state = "capturing";
    break;
  case State::Open:
    status.state = "open";
    break;
  case State::Saved:
    status.state = "saved";
    break;
  }
  status.last_saved = last_saved_;
  status.last_outcome = last_outcome_;
  return status;
}

void BugReportSession::set_state(State state) {
  std::lock_guard<std::mutex> held(lock_);
  state_ = state;
}

void BugReportSession::finish(std::string outcome, std::string saved) {
  std::lock_guard<std::mutex> held(lock_);
  state_ = State::Idle;
  last_outcome_ = std::move(outcome);
  if (!saved.empty())
    last_saved_ = std::move(saved);
  posted_text_.reset();
  posted_save_ = false;
  posted_cancel_ = false;
  posted_close_ = false;
}

void BugReportSession::at_message_pump(SDL_Window *window) {
  State state;
  {
    std::lock_guard<std::mutex> held(lock_);
    state = state_;
  }
  if (!pruned_) {
    root_ =
        std::filesystem::path(x2::config::config_directory()) / "bug-reports";
    Draft::prune_abandoned(root_);
    pruned_ = true;
  }
  if (state == State::Requested) {
    char why[192] = "";
    /* Another capture (the control channel's) may be armed: try again at
       the next pump rather than taking its frame. */
    if (gpu_capture_request(why, (int)sizeof why))
      set_state(State::Capturing);
    return;
  }
  if (state != State::Capturing)
    return;

  const unsigned char *bgra = nullptr;
  uint32_t width = 0, height = 0;
  char why[192] = "";
  const int result =
      gpu_capture_result(&bgra, &width, &height, why, (int)sizeof why);
  if (result == 0)
    return;
  if (result < 0) {
    gpu_capture_discard();
    x2_log_error("bug report: the frame could not be captured: %s\n", why);
    finish(std::string("failed: ") + why, "");
    return;
  }
  size_t png_bytes = 0;
  unsigned char *png =
      x2::native::control_png_from_bgra(bgra, width, height, &png_bytes);
  gpu_capture_discard();
  screen_png_.assign(png, png + (png ? png_bytes : 0));
  std::free(png);

  std::string error;
  std::optional<Draft> draft =
      Draft::open(root_, kApplication, std::chrono::system_clock::now(), error);
  if (!draft) {
    x2_log_error("bug report: cannot open a report under %s: %s\n",
                 root_.string().c_str(), error.c_str());
    finish("failed: " + error, "");
    return;
  }
  if (!capture_screen(*draft)) {
    draft->discard();
    finish("failed: the screenshot could not be written", "");
    return;
  }
  attach_run(*draft);
  set_state(State::Open);
  hold(window, *draft);
}

bool BugReportSession::capture_screen(Draft &draft) {
  std::string error;
  const std::optional<std::filesystem::path> path =
      draft.path_for(kScreenFile, error);
  if (!path || screen_png_.empty())
    return false;
  SDL_IOStream *file = SDL_IOFromFile(path->string().c_str(), "wb");
  if (!file)
    return false;
  const bool written = SDL_WriteIO(file, screen_png_.data(),
                                   screen_png_.size()) == screen_png_.size();
  SDL_CloseIO(file);
  screen_png_.clear();
  return written &&
         draft.attach(kScreenFile, AttachmentRole::Screenshot,
                      "the window as shown, overlays included", error);
}

void BugReportSession::attach_run(Draft &draft) {
  const char *map = k32_last_map_opened();
  draft.add_fact("map", map && *map ? map : "(no map loaded yet)");
  std::string party = x2::control::party_json();
  while (!party.empty() && party.back() == '\n')
    party.pop_back();
  draft.add_fact("party", party);
  draft.add_fact("frames presented", std::to_string(gpu_frames_presented()));
  draft.add_fact("guest seconds", std::to_string(guest_clock_elapsed_s()));

  const std::string &log = RunLog::log_path();
  if (!log.empty())
    attach_text(draft, log, "run.log", AttachmentRole::Context,
                "this run's log up to the report");
  const char *settings = x2::config::settings_store_path();
  const bool has_settings =
      settings &&
      attach_text(draft, settings, kSettingsFile, AttachmentRole::Reproduction,
                  "the port's settings in this run");
  const char *recording = x2::input::input_record_path();
  if (recording && *recording) {
    const std::filesystem::path path(recording);
    attach_copy(draft, path, path.filename().string(),
                AttachmentRole::Reproduction,
                "this run's input recording (--record-input)");
  }

  const std::optional<std::filesystem::path> save = newest_save();
  const std::string save_name = save ? save->filename().string() : "";
  const bool has_save =
      save && attach_copy(draft, *save, save_name, AttachmentRole::Reproduction,
                          "the save the game wrote last");
  draft.add_fact("save", has_save ? save_name : "(none)");

  std::vector<std::string> steps = {
      "from the xmen2 checkout (its .env names the install), run the "
      "command with <this folder> replaced by this folder's path"};
  std::string command = "R=$(mktemp -d) && mkdir -p \"$R/xmen2\"";
  if (has_settings) {
    command += std::string(" && cp \"<this folder>/") + kSettingsFile +
               "\" \"$R/xmen2/\"";
  }
  if (has_save) {
    const std::string save_dir =
        std::string("\"$R/xmen2/") + x2::save::kRetailSaveSubdirectory + "\"";
    command += " && mkdir -p " + save_dir + " && cp \"<this folder>/" +
               save_name + "\" " + save_dir;
    steps.push_back(
        "the game continues from the attached save; the map fact says "
        "where the report was taken, and `loadmap` on the console goes "
        "there when the save is elsewhere");
  } else {
    steps.push_back("there was no save yet: the game starts at its title");
  }
  command += " && XDG_CONFIG_HOME=\"$R\" build/native/x2native";
  if (has_save)
    command += " --set boot.mode=continue";
  draft.set_reproduction(lucent::bug_report::Reproduction{
      .summary = has_save ? "continues from the save the game wrote last, "
                            "with this run's settings"
                          : "starts the game as this run did, without a save",
      .steps = std::move(steps),
      .command = std::move(command),
  });
}

void BugReportSession::pass_posts(bug_report::Form &form) {
  std::optional<lucent::bug_report::PlayerText> text;
  bool save = false, cancel = false, close = false;
  {
    std::lock_guard<std::mutex> held(lock_);
    text.swap(posted_text_);
    std::swap(save, posted_save_);
    std::swap(cancel, posted_cancel_);
    std::swap(close, posted_close_);
  }
  if (text)
    form.fill(*text);
  if (save)
    form.requestSave();
  if (cancel)
    form.requestCancel();
  if (close)
    form.requestClose();
}

void BugReportSession::save(bug_report::Form &form, Draft &draft) {
  std::string error;
  if (!form.attachRecording(draft, LastSeconds::kRate, error)) {
    x2_log_error("bug report: the recording does not go along: %s\n",
                 error.c_str());
    form.includeRecording(false);
  }
  const std::optional<std::filesystem::path> folder =
      draft.commit(form.text(), error);
  if (!folder) {
    x2_log_error("bug report: save refused: %s\n", error.c_str());
    form.rejectSave(error);
    return;
  }
  x2_log_info("bug report: saved %s\n", folder->string().c_str());
  form.showSaved(*folder);
  std::lock_guard<std::mutex> held(lock_);
  state_ = State::Saved;
  last_saved_ = folder->string();
  last_outcome_ = "saved";
}

void BugReportSession::hold(SDL_Window *window, Draft &draft) {
  using Outcome = bug_report::Form::Outcome;
  x2_log_info("bug report: the game is held while the form is open (%s)\n",
              draft.directory().string().c_str());
  guest_clock_freeze();
  const lucent::clip::Clip recording = last_seconds().clip();
  x2::ui::ui_bug_report_show(draft, recording);
  bool quit = false;
  int frames_without_form = 0;
  std::string outcome;
  Uint64 shown = SDL_GetTicksNS();
  while (outcome.empty()) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_EVENT_QUIT ||
          event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        quit = true;
        continue;
      }
      x2::ui::ui_bug_report_event(event);
    }
    const Uint64 now = SDL_GetTicksNS();
    if (bug_report::Form *form = x2::ui::ui_bug_report_form()) {
      form->advance(static_cast<double>(now - shown) * 1e-9);
      pass_posts(*form);
      if (quit && form->outcome() == Outcome::ShowingSaved)
        form->requestClose();
      else if (quit)
        form->requestCancel();
      switch (form->outcome()) {
      case Outcome::Editing:
      case Outcome::ShowingSaved:
        break;
      case Outcome::SaveRequested:
        save(*form, draft);
        break;
      case Outcome::Cancelled:
        draft.discard();
        outcome = "cancelled";
        break;
      case Outcome::Closed:
        outcome = "saved";
        break;
      }
    } else if (++frames_without_form > kFormLoadFrames) {
      x2_log_error("bug report: the form never appeared; the report is "
                   "discarded\n");
      draft.discard();
      outcome = "failed: the form never appeared";
    }
    shown = now;
    /* The last scene again, with the form over it. */
    (void)gpu_frame_repeat();
    SDL_Delay(16);
  }
  x2::ui::ui_bug_report_close();
  last_seconds().clear();
  if (window)
    SDL_StopTextInput(window);
  guest_clock_thaw();
  finish(outcome, "");
  if (quit) {
    SDL_Event again{};
    again.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&again);
  }
}

BugReportSession &bug_report_session() {
  static BugReportSession session;
  return session;
}

} // namespace x2::diagnostics
