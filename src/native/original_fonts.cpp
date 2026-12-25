#include "original_fonts.hpp"

#include "crc32.hpp"
#include "host_files.h"
#include "platform_strings.h"
#include "win_path.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace x2::native {
namespace {

struct FontTexture {
  const char *name;
  std::uint32_t crc32;
};

/* Textures/fonts/<name>.igb of the set the port always loads
   (ui_text_scale.cpp). */
constexpr std::array kOriginal = {
    FontTexture{.name = "x2f_med_hd", .crc32 = 0x31c00f5dU},
    FontTexture{.name = "x2f_big_hd", .crc32 = 0x2aef078cU},
    FontTexture{.name = "x2f_hud_hd", .crc32 = 0x1905d5f3U},
    FontTexture{.name = "font_xmen_digital_hd", .crc32 = 0x3de38778U},
};

} // namespace

bool original_font_letters(const char *name) {
  for (const FontTexture &font : kOriginal) {
    if (strcasecmp(font.name, name) != 0) {
      continue;
    }
    const std::string path =
        std::string{"Textures/fonts/"} + font.name + ".igb";
    FILE *file = host_fopen(k32_open_path(path.c_str(), 0), "rb");
    if (file == nullptr) {
      return false;
    }
    std::vector<unsigned char> chunk(64UL * 1024);
    std::uint32_t crc = 0;
    while (const std::size_t count =
               std::fread(chunk.data(), 1, chunk.size(), file)) {
      crc = crc32_of(chunk.data(), count, crc);
    }
    host_fclose(file);
    return crc == font.crc32;
  }
  return false;
}

} // namespace x2::native
