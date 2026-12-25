/*
 * Which guest addresses follow a CALL. A fault inside translated code has no
 * host frames to walk, so the report finds the guest's callers by the return
 * addresses still on its stack.
 */
#pragma once

#include <array>
#include <cstdint>

namespace x2::diagnostics {

/* The longest CALL encoding: FF /2 with a SIB byte and a 32-bit displacement.
 */
inline constexpr std::uint32_t kLongestCall = 7;

/* Whether the code bytes ending at an address can be a CALL: relative (E8), or
 * indirect (FF /2) in any of its lengths. */
bool ends_in_call(const std::array<std::uint8_t, kLongestCall> &code);

} // namespace x2::diagnostics
