#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace x2::native {

inline constexpr std::array<std::uint32_t, 256> kCrc32Table = [] {
  std::array<std::uint32_t, 256> table{};
  for (std::uint32_t n = 0; n < table.size(); ++n) {
    std::uint32_t crc = n;
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1U) != 0 ? 0xEDB88320U : 0U);
    table[n] = crc;
  }
  return table;
}();

/* CRC-32 as ZIP and PNG use it. Pass the previous result to continue a run. */
constexpr std::uint32_t crc32_of(const unsigned char *bytes, std::size_t count,
                                 std::uint32_t previous = 0) {
  std::uint32_t crc = ~previous;
  for (std::size_t i = 0; i < count; ++i)
    crc = kCrc32Table[(crc ^ bytes[i]) & 0xFFU] ^ (crc >> 8);
  return ~crc;
}

} // namespace x2::native
