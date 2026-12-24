/*
 * d3d8_objects_by_guest.h: every object added is found by its own address, past
 * the table's growth, and an address nobody added is none of ours.
 */
#include "d3d8_objects_by_guest.h"

#include <stdio.h>

struct D3D8Object {
  uint32_t guest;
};

int main(void) {
  constexpr unsigned kObjects = 5000u; /* the table starts at 1024 slots */
  static D3D8Object objects[kObjects];
  x2::d3d8::ObjectsByGuest table;
  int fails = 0;
  fails += table.find(0u) != nullptr || table.find(0x10000000u) != nullptr;
  for (unsigned i = 0; i < kObjects; i++) {
    /* As the guest heap hands them out: 16 bytes apart. */
    objects[i].guest = 0x10000000u + i * 16u;
    table.add(objects[i].guest, &objects[i]);
  }
  for (unsigned i = 0; i < kObjects; i++) {
    fails += table.find(objects[i].guest) != &objects[i];
    fails += table.find(objects[i].guest + 4u) != nullptr;
  }
  fails += table.find(0u) != nullptr;
  if (fails) {
    fprintf(stderr, "test_d3d8_objects_by_guest: %d wrong answer(s)\n", fails);
    return 1;
  }
  puts("d3d8_objects_by_guest: ok");
  return 0;
}
