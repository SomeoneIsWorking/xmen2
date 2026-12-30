#ifndef X2_KEPT_MAPS_HPP
#define X2_KEPT_MAPS_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/* What the game remembers of the maps it has no room for. It keeps the record
   of five (external/xmen2-decomp/docs/notes/map_records.md); the ones it
   replaces are kept here, with their names as text, since the game's table of
   names does not outlast them. No guest: src/native/map_memory.cpp has it. */
namespace x2::save {

struct KeptMap {
  std::string name;
  /* The game's own bytes, its names in it left out. */
  std::vector<std::uint8_t> record;
  /* The two names of each entry. */
  std::vector<std::array<std::string, 2>> entries;

  bool operator==(const KeptMap &) const = default;
};

class KeptMaps {
public:
  /* In place of what was kept of the same map. */
  void keep(KeptMap map);
  bool has(std::string_view name) const;
  /* The map's, which is no longer kept. */
  std::optional<KeptMap> take(std::string_view name);
  void clear() { maps_.clear(); }
  std::size_t size() const { return maps_.size(); }

  std::vector<std::uint8_t> packed() const;
  /* False leaves none: the bytes are not what `packed` gives. */
  bool unpack(std::span<const std::uint8_t> bytes);

private:
  std::vector<KeptMap> maps_;
};

/* Ties a file of kept maps to a save: 64 bits of the bytes the game writes for
   its own records. */
std::uint64_t digest_of(std::span<const std::uint8_t> bytes);

} // namespace x2::save

#endif
