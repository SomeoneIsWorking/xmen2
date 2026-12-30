#include "online_play.hpp"

#include <cctype>
#include <utility>

namespace x2::net {
namespace {

using State = OnlineView::State;
using Stage = Friends::Stage;

OnlineView ended(std::string failure, bool retry) {
  return {.state = State::Ended,
          .failure = sentence(std::move(failure)),
          .retry = retry};
}

} // namespace

std::string sentence(std::string words) {
  if (!words.empty()) {
    words[0] =
        static_cast<char>(std::toupper(static_cast<unsigned char>(words[0])));
    if (words.back() != '.') {
      words += '.';
    }
  }
  return words;
}

OnlineView OnlinePlay::follow(const OnlineFacts &facts, double now) {
  const Friends::Shown &friends = facts.friends;
  if (friends.stage != Stage::Connected || facts.moving) {
    friend_since_ = -1.0;
  }
  if (facts.asking) {
    return {.state = State::Connecting};
  }
  if (facts.players >= 2u && facts.in_level) {
    played_ = true;
    return {.state = State::Playing,
            .code = friends.hosting ? friends.code : std::string{},
            .players = facts.players};
  }
  switch (friends.stage) {
  case Stage::Gathering:
  case Stage::Waiting:
    played_ = false;
    return {.state = friends.hosting ? State::Waiting : State::Connecting,
            .code = friends.code,
            .players = friends.hosting ? 1u : 0u};
  case Stage::Connecting:
    played_ = false;
    return {.state = State::Connecting};
  case Stage::Failed:
    return ended(friends.problem, true);
  case Stage::Connected:
  case Stage::Idle:
    break;
  }
  if (facts.moving) {
    return {.state = State::Connecting};
  }
  if (played_) {
    return ended({}, false);
  }
  if (friends.stage != Stage::Connected) {
    return {};
  }
  if (!facts.problem.empty()) {
    return ended(facts.problem, facts.problem_passes);
  }
  if (friend_since_ < 0.0) {
    friend_since_ = now;
  }
  if (now - friend_since_ > kGameSeconds) {
    return ended("no game with the friend began", true);
  }
  return {.state = State::Connecting};
}

} // namespace x2::net
