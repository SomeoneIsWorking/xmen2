/* An item sold and another taken in its place: whatever still holds the sold
   one must not see the other, and a full pool must say so. */
#include "handle_slots.hpp"

#include <cstdio>

int main() {
  x2::native::HandleSlots slots(4u);
  const std::uint32_t first = *slots.take();
  for (int i = 0; i < 3; ++i)
    slots.take();
  bool ok = first != 0u && slots.used() == 4u && !slots.take();
  ok = ok && slots.give_back(first) && !slots.valid(first) &&
       !slots.give_back(first);
  const auto again = slots.take();
  ok = ok && again && slots.place(*again) == slots.place(first) &&
       *again != first && slots.valid(*again) && !slots.valid(first);
  std::puts(ok ? "handle slots: ok" : "handle slots: FAILED");
  return ok ? 0 : 1;
}
