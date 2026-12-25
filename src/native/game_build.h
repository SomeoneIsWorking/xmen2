/* Which build of the game an XMen2.exe is. The port replaces functions at
 * fixed addresses, so only the build it was made for can run. */
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace x2::native {

/* One 4 KiB page of the game's code and its CRC-32. */
struct GameCodePage {
  std::uint32_t rva;
  std::uint32_t crc32;
};

constexpr std::size_t kGameCodePageSize = 0x1000;
constexpr std::size_t kGameCodePageCount = 16;

/* Pages spread over the code of the accepted build (game_build_pages.cpp). */
extern const GameCodePage kGameCodePages[kGameCodePageCount];

/* Empty when the PE file at `path` holds the accepted build's code, else what
 * to tell the player. A copy with a few patched bytes is the same build. */
std::string game_build_refusal(const char *path);

} // namespace x2::native
