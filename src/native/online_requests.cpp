#include "online_requests.hpp"

#include "boot_mode_runtime.h"
#include "lan_coordinator.hpp"
#include "lan_session_director.hpp"
#include "popup_question.hpp"
#include "retail_front_end.hpp"
#include "retail_net_session.hpp"
#include "x2_log.h"

#include <utility>

namespace x2::lan {
namespace {

using net::Friends;

/* Asks as the pause menu's Quit Game does; its yes runs mainMenuExit(). */
constexpr const char *kQuitQuestion = "mainmenuexit";
/* The question is up on the next frame, or never. */
constexpr double kQuestionSeconds = 5.0;
/* What a yes runs comes after the box has closed. */
constexpr double kAnswerSeconds = 2.0;
constexpr const char *kStayed = "The open game goes on, so no other was joined";

bool meeting(const Friends::Shown &shown) {
  return shown.stage == Friends::Stage::Gathering ||
         shown.stage == Friends::Stage::Waiting ||
         shown.stage == Friends::Stage::Connecting;
}

std::string problem_text(bool &passes) {
  passes = false;
  switch (coordinator().friend_version()) {
  case net::presence::FriendVersion::Older:
    return "The friend's game is an older version and has to be updated";
  case net::presence::FriendVersion::Newer:
    return "The friend's game is a newer version, and this one has to be "
           "updated";
  case net::presence::FriendVersion::Same:
    break;
  }
  passes = true;
  return coordinator().game_problem();
}

} // namespace

bool OnlineRequests::host(std::string &error) {
  if (asked_) {
    error = "There is a question in the game to answer first.";
    return false;
  }
  if (coordinator().client()) {
    error = "This is a friend's game: only its host can ask others in.";
    return false;
  }
  Friends &friends = coordinator().friends();
  const Friends::Shown shown = friends.shown();
  if (meeting(shown) && !shown.hosting) {
    error = "A friend's game is being joined.";
    return false;
  }
  coordinator().go_online();
  if (!meeting(shown) && !friends.invite(error)) {
    return false;
  }
  stayed_ = false;
  if (players_ < 2u) {
    play_.forget();
  }
  start_level_ = !coordinator().playing();
  native::boot_mode_runtime_ask(config::BootMode::Continue);
  look();
  return true;
}

bool OnlineRequests::join(const std::string &code, std::string &error) {
  if (asked_) {
    error = "There is a question in the game to answer first.";
    return false;
  }
  coordinator().go_online();
  Friends &friends = coordinator().friends();
  if (!Friends::is_invite(code)) {
    /* The reply of a friend to this host's code; anything else is refused. */
    return friends.paste(code, error);
  }
  if (players_ != 0u) {
    error = "An online game is open. Leave it first.";
    return false;
  }
  stayed_ = false;
  start_level_ = false;
  play_.forget();
  if (coordinator().playing()) {
    code_ = code;
    ask();
  } else {
    if (!friends.paste(code, error)) {
      return false;
    }
    native::boot_mode_runtime_ask(config::BootMode::Menu);
  }
  look();
  return true;
}

bool OnlineRequests::leave(std::string &error) {
  if (asked_) {
    error = "There is a question in the game to answer first.";
    return false;
  }
  start_level_ = false;
  stayed_ = false;
  if (session_director().directing()) {
    error = "The game is being joined. Leave it once it has begun.";
    return false;
  }
  /* Everyone in a running game goes on alone, where they stand. */
  coordinator().leave_friends();
  play_.forget();
  leaving_ = players_ >= 2u;
  look();
  return true;
}

void OnlineRequests::ask() {
  asked_ = true;
  question_queued_ = false;
  question_seen_ = false;
  left_ = false;
}

void OnlineRequests::end_question() {
  asked_ = false;
  code_.clear();
}

void OnlineRequests::follow_question(const CPU &cpu, double now) {
  if (!asked_) {
    return;
  }
  const bool up = native::popup_question::any_up(cpu);
  if (left_) {
    if (coordinator().playing()) {
      return;
    }
    if (std::string error; !coordinator().friends().paste(code_, error)) {
      x2_log_error("online: the code was refused after all: %s", error.c_str());
    }
    end_question();
    return;
  }
  if (!question_queued_) {
    if (up) {
      return; /* another question of the game comes first */
    }
    question_queued_ = retail::FrontEnd::queue_command(cpu, kQuitQuestion);
    asked_at_ = now;
    return;
  }
  if (up) {
    question_seen_ = true;
    asked_at_ = now;
  }
  if (now - asked_at_ < (question_seen_ ? kAnswerSeconds : kQuestionSeconds)) {
    return;
  }
  x2_log_info("online: the level goes on (%s)",
              question_seen_ ? "answered no" : "no question came up");
  stayed_ = true;
  end_question();
}

void OnlineRequests::poll(const CPU &cpu, double now) {
  now_ = now;
  SessionDirector &director = session_director();
  players_ = retail::NetSession(cpu).player_count();
  moving_ = director.directing() || coordinator().joining();
  in_level_ = coordinator().playing() && director.menu() != "host" &&
              director.menu() != "join";
  if (leaving_ && players_ < 2u) {
    leaving_ = false;
    play_.forget();
  }
  follow_question(cpu, now);
  start_level_ = start_level_ && !coordinator().playing();
  if (start_level_ && director.menu() == "main" && !moving_ &&
      !native::popup_question::any_up(cpu) &&
      director.request(SessionDirector::Role::Play)) {
    start_level_ = false;
  }
  look();
}

void OnlineRequests::look() {
  net::OnlineFacts facts;
  facts.friends = coordinator().friends().shown();
  facts.players = players_;
  facts.in_level = in_level_;
  facts.moving = moving_;
  facts.asking = asked_;
  facts.problem = problem_text(facts.problem_passes);
  view_ = stayed_ ? net::OnlineView{.state = net::OnlineView::State::Ended,
                                    .failure = net::sentence(kStayed),
                                    .retry = true}
                  : play_.follow(facts, now_);
}

namespace {
OnlineRequests g_requests;
} // namespace

OnlineRequests &online_requests() { return g_requests; }

} // namespace x2::lan
