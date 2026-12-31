/*
 * The game written at a frame's start and gone on with from there by a new
 * process: its memory, the main thread's registers and what each owner keeps
 * for it (kept_state.h, kept_objects.h).
 */
#pragma once

#include <cstdint>
#include <string>

struct X86pCpu;

namespace x2::native {

/* Asks for the game to be written to `path` at the next frame it can be, and
   waits for that. Empty once it is written, or why it was not. From any thread
   but the game's. */
std::string suspended_game_ask(const std::string &path);

/* At the start of each of the game's frames, on its thread. */
void suspended_game_service(const X86pCpu &cpu);

/* Runs the program from `entry`, or on from where a suspended game stood.
   Holds the guest lock. */
void game_run(X86pCpu &cpu, uint32_t entry);

} // namespace x2::native
