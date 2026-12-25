#include "guest_call_sites.hpp"

#include <cstddef>

namespace x2::diagnostics {
namespace {

/* The length of an FF /2 operand from its ModRM (and SIB) byte, with the
 * opcode, or 0 when the byte is not a /2. */
std::size_t indirect_call_length(std::uint8_t modrm, std::uint8_t sib) {
  if (((modrm >> 3) & 7) != 2) {
    return 0;
  }
  const int mode = modrm >> 6;
  const int base = modrm & 7;
  if (mode == 3) {
    return 2;
  }
  std::size_t length = 2;
  bool wide = mode == 2;
  if (base == 4) {
    ++length;
    wide = wide || (mode == 0 && (sib & 7) == 5);
  } else {
    wide = wide || (mode == 0 && base == 5);
  }
  return length + (wide ? 4 : 0) + (mode == 1 ? 1 : 0);
}

} // namespace

bool ends_in_call(const std::array<std::uint8_t, kLongestCall> &code) {
  if (code[kLongestCall - 5] == 0xe8) {
    return true;
  }
  for (std::size_t length = 2; length <= kLongestCall; ++length) {
    const std::size_t at = kLongestCall - length;
    if (code.at(at) == 0xff &&
        indirect_call_length(code.at(at + 1),
                             length > 2 ? code.at(at + 2) : 0) == length) {
      return true;
    }
  }
  return false;
}

} // namespace x2::diagnostics
