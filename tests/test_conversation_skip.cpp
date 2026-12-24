/* Skipping an ordinary conversation: where it stops, and what it answers. */
#include "conversation_player.h"
#include "conversation_skip.h"
#include "cutscene_dialogue.h"

#include <cstdio>
#include <vector>

using namespace x2::native;

namespace {

int failures = 0;
/* The conversation: the state on each line, and the line shown. */
std::vector<ConversationPlayerState> script;
unsigned at;
unsigned answered;
bool answers = true;

void check(const char *what, bool ok) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    failures++;
  }
}

unsigned skip(std::vector<ConversationPlayerState> lines) {
  script = std::move(lines);
  at = 0;
  answered = 0;
  return conversation_skip(nullptr);
}

} // namespace

void x2_log_info(const char *, ...) {}
void x2_log_error(const char *, ...) {}

ConversationPlayerState
x2::native::conversation_player_state(struct X86pCpu *) {
  return at < script.size() ? script[at] : CONVERSATION_PLAYER_INACTIVE;
}

int x2::native::cutscene_dialogue_advance(struct X86pCpu *) {
  if (!answers)
    return 0;
  answered++;
  at++;
  return 1;
}

int main() {
  constexpr auto line = CONVERSATION_PLAYER_DETERMINISTIC;
  constexpr auto choice = CONVERSATION_PLAYER_CHOICE;

  check("three lines are answered to the end",
        skip({line, line, line}) == 3u && answered == 3u && at == 3u);
  check("a choice is never answered",
        skip({line, line, choice, line}) == 2u && at == 2u);
  check("a skip on a choice does nothing", skip({choice, line}) == 0u);
  check("a line still being prepared is left alone",
        skip({CONVERSATION_PLAYER_WAITING, line}) == 0u);

  script = {choice};
  at = 0;
  check("no skip is offered on a choice", !conversation_skippable(nullptr));
  script = {line};
  check("a skip is offered on a single response",
        conversation_skippable(nullptr));
  script.clear();
  check("no skip is offered without a conversation",
        !conversation_skippable(nullptr));

  answers = false;
  check("a line the game does not take ends the skip", skip({line}) == 0u);
  answers = true;
  check("a conversation without an end is given up on",
        skip(std::vector<ConversationPlayerState>(1000, line)) < 1000u);

  if (!failures)
    std::printf("conversation skip: ok\n");
  return failures != 0;
}
