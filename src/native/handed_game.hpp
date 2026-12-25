/* A game folder that a computer left for the app over adb (shared
 * android-port docs/remote-setup.md): checked with the setup screen's own
 * rules, then kept beside where it was left, so it is never stored twice. */
#pragma once

#include <filesystem>
#include <string>

namespace x2::native {

struct HandedGame {
  std::string directory; /* holds XMen2.exe; empty when there is no game */
  std::string saves;     /* its saves and settings, beside the game */
  std::string refusal;   /* why the folder left there cannot be used */
};

/* `external` is the app's own folder on shared storage. The computer hands
 * over `game`, and `saves` when there are any; saves already there stay. */
HandedGame handed_game(const std::filesystem::path &external);

} // namespace x2::native
