/* The maps the game has no room to remember: what was kept comes back as it
   was, also through a file, and a damaged file brings nothing back. */
#include "kept_maps.hpp"

#include <cassert>
#include <cstdio>

using x2::save::KeptMap;
using x2::save::KeptMaps;

namespace {

KeptMap a_map(const char *name, std::uint8_t mark) {
  KeptMap map;
  map.name = name;
  map.record.assign(0x55e0, 0);
  map.record[4] = mark;
  map.record[9] = 7;
  map.record[0x1000] = mark;
  map.record.back() = mark;
  map.entries = {{"", ""}, {"door_01", "act1/deadzone/deadzone2"}};
  return map;
}

} // namespace

int main() {
  KeptMaps maps;
  maps.keep(a_map("act1/deadzone/deadzone1", 1));
  maps.keep(a_map("act2/jungle/jungle1", 2));
  /* Left again: the newer memory counts. */
  maps.keep(a_map("ACT1/deadzone/deadzone1", 3));
  assert(maps.size() == 2);

  const std::vector<std::uint8_t> file = maps.packed();
  assert(file.size() < 0x55e0);
  KeptMaps loaded;
  assert(loaded.unpack(file));
  assert(loaded.has("act2/jungle/jungle1"));
  assert(loaded.take("act2/jungle/jungle1") == a_map("act2/jungle/jungle1", 2));
  assert(!loaded.has("act2/jungle/jungle1"));
  const auto dead = loaded.take("act1/deadzone/deadzone1");
  assert(dead && dead->record[4] == 3);
  assert(!loaded.take("act3/madri/madri5"));

  for (std::size_t length = 0; length < file.size(); ++length) {
    const std::vector<std::uint8_t> cut(
        file.begin(), file.begin() + static_cast<std::ptrdiff_t>(length));
    KeptMaps none = maps;
    assert(!none.unpack(cut) && none.size() == 0);
  }
  std::puts("kept maps: ok");
  return 0;
}
