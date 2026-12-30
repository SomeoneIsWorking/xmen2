#include "handle_slots.hpp"

namespace x2::native {

HandleSlots::HandleSlots(std::uint32_t capacity) {
  slots_.reserve(capacity);
  for (std::uint32_t i = 0; i < capacity; ++i) {
    slots_.push_back({capacity | i, false});
    free_.push_back(i);
  }
}

std::optional<std::uint32_t> HandleSlots::take() {
  if (free_.empty())
    return std::nullopt;
  Slot &slot = slots_[free_.front()];
  free_.pop_front();
  slot.used = true;
  return slot.handle;
}

bool HandleSlots::give_back(std::uint32_t handle) {
  if (!valid(handle))
    return false;
  const auto capacity = static_cast<std::uint32_t>(slots_.size());
  Slot &slot = slots_[place(handle)];
  slot.used = false;
  slot.handle += capacity;
  /* The game takes a handle for a signed number. */
  if (slot.handle > INT32_MAX)
    slot.handle = capacity | place(handle);
  free_.push_back(place(handle));
  return true;
}

bool HandleSlots::valid(std::uint32_t handle) const {
  const Slot &slot = slots_[place(handle)];
  return slot.used && slot.handle == handle;
}

} // namespace x2::native
