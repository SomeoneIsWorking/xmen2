#ifndef X2_MAP_PATH_HPP
#define X2_MAP_PATH_HPP

#include "guest_call.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace x2::native {

/* The map path FUN_00484ce0 compares ("act2/savage/savage1"), in the map it is
   given; set before the map loads. */
inline constexpr std::uint32_t kMapPath = 0x1e0u;
inline constexpr std::size_t kMapPathLimit = 128u;

inline std::string map_path(std::uint32_t map) {
  return std::string(guest::guest_string(map + kMapPath, kMapPathLimit));
}

} // namespace x2::native

#endif
