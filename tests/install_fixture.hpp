/* A stand-in XMen2.exe for the install tests: a PE file whose code section
 * holds the pages install_fixture_pages.cpp names. */
#pragma once

#include "crc32.hpp"
#include "game_build.h"

#include <array>
#include <cstddef>
#include <string>

namespace install_fixture {

constexpr std::size_t kPage = x2::native::kGameCodePageSize;
constexpr std::size_t kPages = x2::native::kGameCodePageCount;
constexpr unsigned kCodeRva = 0x1000;
/* Not the RVA, so a check that reads by RVA alone fails. */
constexpr unsigned kCodeOffset = 0x400;

constexpr std::array<unsigned char, kPage> code_page(std::size_t index) {
  std::array<unsigned char, kPage> page{};
  for (std::size_t i = 0; i < kPage; ++i)
    page[i] = static_cast<unsigned char>(i * (2 * index + 3) + index);
  return page;
}

inline std::string executable() {
  std::string image(kCodeOffset, '\0');
  const auto put = [&image](std::size_t at, unsigned value, int bytes) {
    for (int i = 0; i < bytes; ++i)
      image[at + static_cast<std::size_t>(i)] =
          static_cast<char>(value >> (8 * i));
  };
  image.replace(0, 2, "MZ");
  put(0x3c, 0x80, 4);
  image.replace(0x80, 2, "PE");
  put(0x84, 0x014c, 2); /* x86 */
  put(0x86, 1, 2);      /* one section */
  put(0x94, 0xe0, 2);   /* optional header size */
  put(0x98, 0x010b, 2); /* PE32 */
  constexpr std::size_t section = 0x98 + 0xe0;
  image.replace(section, 5, ".text");
  put(section + 8, kPage * kPages, 4);
  put(section + 12, kCodeRva, 4);
  put(section + 16, kPage * kPages, 4);
  put(section + 20, kCodeOffset, 4);
  for (std::size_t i = 0; i < kPages; ++i) {
    const auto page = code_page(i);
    image.append(page.begin(), page.end());
  }
  return image;
}

/* The same file with one byte changed in each of the first `pages` pages. */
inline std::string patched_executable(std::size_t pages) {
  std::string image = executable();
  for (std::size_t i = 0; i < pages; ++i)
    image[kCodeOffset + i * kPage] ^= 0x55;
  return image;
}

} // namespace install_fixture
