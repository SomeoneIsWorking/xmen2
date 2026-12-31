/*
 * What a suspended game's file holds: the game's memory, the main thread's
 * registers and what each owner keeps for it (kept_state.h, kept_objects.h).
 */
#pragma once

#include <game_suspend/store.hpp>

#include <cstdint>
#include <vector>

struct X86pCpu;

namespace x2::native {

/* The game as it stands at the entry of its frame function. Throws kept::Error
   when it cannot be suspended there. The parts are written before the frame
   goes on. */
std::vector<game_suspend::Part> suspended_image_take(const X86pCpu &cpu);

/* A game read back, and gone on with. */
class SuspendedImage {
public:
  /* Reads what can be judged before anything of this process is replaced.
     Throws kept::Error. */
  explicit SuspendedImage(game_suspend::Reading &reading);

  /* Puts all of it in place. Throws kept::Error, and the process is then of no
     more use. */
  void load(X86pCpu &cpu);

  /* The frame function runs as it would have, then the program around it. */
  void go_on(X86pCpu &cpu) const;

private:
  game_suspend::Reading &reading_;
  std::vector<std::byte> start_;
  std::uint32_t outer_esp_ = 0;
};

} // namespace x2::native
