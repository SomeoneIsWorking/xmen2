#ifndef X2_HANDLE_SLOTS_HPP
#define X2_HANDLE_SLOTS_HPP

#include "kept_state.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace x2::native {

/* Numbered places handed out by handle, as the game's own pools do it: a handle
   is never 0, and one that was given back stays invalid when its place is taken
   again. */
class HandleSlots {
public:
  /* `capacity` is a power of two. */
  explicit HandleSlots(std::uint32_t capacity);

  /* A new handle, or nothing when all places are taken. The place given back
     longest ago comes first. */
  std::optional<std::uint32_t> take();
  bool give_back(std::uint32_t handle);
  bool valid(std::uint32_t handle) const;
  /* The place a handle stands for, valid or not. */
  std::uint32_t place(std::uint32_t handle) const {
    return handle & (static_cast<std::uint32_t>(slots_.size()) - 1u);
  }
  std::uint32_t used() const {
    return static_cast<std::uint32_t>(slots_.size() - free_.size());
  }

  void state(kept::Stream &stream) {
    stream.list(slots_);
    std::vector<std::uint32_t> free(free_.begin(), free_.end());
    stream.list(free);
    free_.assign(free.begin(), free.end());
  }

private:
  struct Slot {
    std::uint32_t handle;
    bool used;
  };
  std::vector<Slot> slots_;
  std::deque<std::uint32_t> free_;
};

} // namespace x2::native

#endif
