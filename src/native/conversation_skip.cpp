#include "conversation_skip.h"

#include "conversation_player.h"
#include "cutscene_dialogue.h"
#include "x2_log.h"

namespace x2::native {
namespace {

/* Far beyond any authored run of single responses: a record that leads back
   to itself must not hang the game. */
constexpr unsigned kMostLines = 256u;

} // namespace

bool conversation_skippable(struct X86pCpu *cpu) {
  return conversation_player_state(cpu) == CONVERSATION_PLAYER_DETERMINISTIC;
}

unsigned conversation_skip(struct X86pCpu *cpu) {
  unsigned lines = 0;

  while (lines < kMostLines && conversation_skippable(cpu)) {
    if (!cutscene_dialogue_advance(cpu)) {
      x2_log_error("conversation skip: line %u could not be answered; the "
                   "conversation stays up.\n",
                   lines + 1u);
      break;
    }
    lines++;
  }
  if (lines == kMostLines)
    x2_log_error("conversation skip: still on single responses after %u "
                 "lines; stopped.\n",
                 lines);
  if (lines)
    x2_log_info("conversation skip: %u line(s), %s.\n", lines,
                conversation_player_state(cpu) == CONVERSATION_PLAYER_CHOICE
                    ? "up to a choice"
                    : "to the end");
  return lines;
}

} // namespace x2::native
