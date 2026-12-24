#pragma once

struct X86pCpu;

namespace x2::native {

/* Skip an ordinary conversation, one no cutscene owns: every line with a
 * single response is answered through the game's own chooseResponse with its
 * voice suppressed, so the scripts, quests and rewards behind it run. It
 * stops where the player has something to choose, and at the end. */
bool conversation_skippable(struct X86pCpu *cpu);
/* The lines answered. */
unsigned conversation_skip(struct X86pCpu *cpu);

} // namespace x2::native
