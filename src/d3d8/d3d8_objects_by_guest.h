/*
 * d3d8_objects_by_guest.h -- the COM objects by the guest address the game
 * holds them by.
 *
 * A pointer arriving as a this-pointer or an argument is found, or REJECTED,
 * without reading what it points at: a frame binds thousands of objects spread
 * over memory, and every read on the way to one is a wait. An object keeps its
 * address for good (d3d8_object_release retires it), so nothing is taken out.
 */
#ifndef X2_D3D8_OBJECTS_BY_GUEST_H
#define X2_D3D8_OBJECTS_BY_GUEST_H

#include <stddef.h>
#include <stdint.h>

#include <vector>

struct D3D8Object;

namespace x2::d3d8 {

class ObjectsByGuest {
public:
  /* The object at `guest`, or NULL when that is none of ours. */
  D3D8Object *find(uint32_t guest) const {
    return guest ? slots_[place(guest)].object : nullptr;
  }

  /* `guest` is not 0 and not in the table yet. */
  void add(uint32_t guest, D3D8Object *object) {
    if (2u * ++count_ > slots_.size()) {
      std::vector<Slot> old(2u * slots_.size());
      old.swap(slots_);
      for (const Slot &slot : old) {
        if (slot.guest) {
          slots_[place(slot.guest)] = slot;
        }
      }
    }
    slots_[place(guest)] = {guest, object};
  }

private:
  struct Slot {
    uint32_t guest = 0; /* 0 where the slot is empty */
    D3D8Object *object = nullptr;
  };

  /* Where `guest` is, or the empty slot it would go to. */
  size_t place(uint32_t guest) const {
    const size_t mask = slots_.size() - 1u;
    size_t at = ((guest * 0x9e3779b1u) >> 12) & mask;
    while (slots_[at].guest && slots_[at].guest != guest) {
      at = (at + 1u) & mask;
    }
    return at;
  }

  /* Open addressing: a power of two, at least twice the objects. */
  std::vector<Slot> slots_ = std::vector<Slot>(1024u);
  size_t count_ = 0;
};

} // namespace x2::d3d8

#endif
