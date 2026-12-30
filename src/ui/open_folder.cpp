#include "open_folder.hpp"

#include "../native/x2_log.h"

#include <SDL3/SDL.h>

#include <string>
#include <string_view>

namespace x2::ui {

void open_folder(const std::filesystem::path &folder) {
  constexpr std::string_view kPlain =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~/:";
  constexpr std::string_view kHex = "0123456789ABCDEF";
  const std::u8string path = folder.generic_u8string();
  std::string url = path.starts_with(u8'/') ? "file://" : "file:///";
  for (const char8_t letter : path) {
    const auto byte = static_cast<unsigned char>(letter);
    if (kPlain.find(static_cast<char>(byte)) != std::string_view::npos) {
      url += static_cast<char>(byte);
    } else {
      url += '%';
      url += kHex[byte >> 4U];
      url += kHex[byte & 15U];
    }
  }
  if (!SDL_OpenURL(url.c_str())) {
    x2_log_error("ui: the folder could not be shown: %s\n", SDL_GetError());
  }
}

} // namespace x2::ui
