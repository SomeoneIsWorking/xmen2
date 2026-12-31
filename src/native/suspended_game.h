/*
 * When the game is suspended and gone on with (plan 307), on
 * shared/game-suspend: its one file lies in the port's own folder, never among
 * the saves. What it holds is suspended_image.h.
 */
#pragma once

#include <cstdint>
#include <functional>
#include <string>

struct X86pCpu;

namespace x2::native {

/* Why the game cannot be suspended now, for the player; empty when it can. On
   the game's thread. */
std::string suspended_game_refusal();

/* Asks for the game to be written at the next frame it can be. `told` runs
   then, on the game's thread, with nothing once it is on disk, or with why not.
   From any thread. */
void suspended_game_ask(std::function<void(const std::string &refused)> told);

/* Closes the port as its window's own button does. */
void suspended_game_close();

/* At the start of each of the game's frames, on its thread. */
void suspended_game_service(const X86pCpu &cpu);

/* The game is quitting by itself with `code`: a suspended one from before is
   over, unless that is an error. */
void suspended_game_quit(std::uint32_t code);

/* Who started the port decides whether it goes on: openSU, with `wanted`, and
   told how that ended. Without this it does whenever there is something to go
   on from. Before game_run. */
void suspended_game_resume(
    bool wanted, std::function<void(const std::string &refused)> told);

/* Runs the program from `entry`, or on from where a suspended game stood.
   Holds the guest lock. */
void game_run(X86pCpu &cpu, uint32_t entry);

} // namespace x2::native
