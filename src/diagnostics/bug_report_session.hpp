/*
 * x2::diagnostics::BugReportSession -- the in-game bug report, from keyboard
 * F8 to a saved bug-report/1 folder under <user data>/bug-reports.
 *
 * The report itself (the folder, report.json, README.md) is Lucent's
 * (lucent/bug_report.h) and the form is shared/bug-report's. This owner is
 * xmen2's half: when a report is taken, what it carries, and holding the game
 * still while the player writes it.
 *
 *   1. request(): the F8 key (win32_events.cpp; retail
 *      binds B, the shared ports' key, to BindPower) or GET /bugreport?open=1.
 *   2. The next message pump arms a capture of the next presented frame, so
 *      the screenshot is the frame as shown, overlays included.
 *   3. The pump after that frame opens the draft, attaches the screenshot,
 *      the run log, the newest save and the settings, records the map and
 *      the party, takes the last seconds (last_seconds.hpp), and holds the
 * guest's main thread there: guest time stands still (guest_clock_freeze), idle
 * frames re-present the last scene with the form over it, and host events go to
 * the form until the player saves or cancels.
 *   4. After a save the form says where the report lies, until it is closed.
 *
 * Every call is on the guest's main thread at its message pump, except the
 * control-channel ones, which only post and read under the lock.
 */
#pragma once

#include <lucent/bug_report.h>

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct SDL_Window;

namespace bug_report {
class Form;
}

namespace x2::diagnostics {

class BugReportSession {
public:
  /* What the control channel reads: GET /bugreport. */
  struct Status {
    std::string state; /* idle, capturing, open, saved */
    std::string last_saved;
    std::string last_outcome; /* saved, cancelled, failed: <why> */
  };

  /* Ask for a report. Repeated requests before it opens are one report. */
  void request();

  /* Keyboardless driving (the control channel): replace the text, save or
     cancel the open form, close the page after a save. Each is applied on the
     next held frame. */
  void post_text(lucent::bug_report::PlayerText text);
  void post_save();
  void post_cancel();
  void post_close();
  Status status();

  /* The guest's main thread at its message pump. Holds there while a report
     is open. */
  void at_message_pump(SDL_Window *window);

private:
  enum class State { Idle, Requested, Capturing, Open, Saved };

  bool capture_screen(lucent::bug_report::Draft &draft);
  void attach_run(lucent::bug_report::Draft &draft);
  void hold(SDL_Window *window, lucent::bug_report::Draft &draft);
  /* What the control channel posted, given to the form. */
  void pass_posts(bug_report::Form &form);
  /* Commits what the form holds; the form shows where, or why not. */
  void save(bug_report::Form &form, lucent::bug_report::Draft &draft);
  void set_state(State state);
  void finish(std::string outcome, std::string saved);

  std::mutex lock_;
  State state_ = State::Idle;
  bool pruned_ = false;
  std::optional<lucent::bug_report::PlayerText> posted_text_;
  bool posted_save_ = false;
  bool posted_cancel_ = false;
  bool posted_close_ = false;
  std::string last_saved_;
  std::string last_outcome_;
  std::filesystem::path root_;
  /* The captured frame, between the pump that collects it and the draft. */
  std::vector<unsigned char> screen_png_;
};

/* The process's one session. */
BugReportSession &bug_report_session();

} // namespace x2::diagnostics
