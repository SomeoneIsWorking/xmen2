/* A game folder left by a computer: refused by its reason, taken without a
 * copy, and never put over the player's saves. */
#include "handed_game.hpp"
#include "install_fixture.hpp"
#include "install_requirements.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool condition, const char *what) {
  std::printf("  %s  %s\n", condition ? "pass" : "FAIL", what);
  failures += condition ? 0 : 1;
}

void write(const fs::path &path, const std::string &text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

std::string read(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

void put_game(const fs::path &folder, const std::string &executable) {
  for (const char *name : x2_install_required_images)
    write(folder / name, "library");
  for (const char *name : x2_install_required_content)
    write(folder / name, "content");
  write(folder / "XMen2.exe", executable);
}

} // namespace

int main() {
  const fs::path root = fs::current_path() / "handed-game-test";
  fs::remove_all(root);
  fs::create_directories(root);

  x2::native::HandedGame game = x2::native::handed_game(root);
  check(game.directory.empty() && game.refusal.empty(),
        "nothing left and nothing held is no game and no complaint");

  put_game(root / "handed/game",
           install_fixture::patched_executable(install_fixture::kPages));
  game = x2::native::handed_game(root);
  check(game.directory.empty() &&
            game.refusal.find("different version") != std::string::npos,
        "another build is refused by name");
  check(read(root / "handed.refused").find("different version") !=
            std::string::npos,
        "the computer can read why");
  check(fs::exists(root / "handed/game/XMen2.exe"),
        "the refused files stay where they are");

  write(root / "game/half.txt", "what is left of a broken game");
  put_game(root / "handed/game", install_fixture::executable());
  write(root / "handed/saves/slot", "handed");
  game = x2::native::handed_game(root);
  check(fs::path(game.directory) == root / "game" && game.refusal.empty(),
        "a good game is taken");
  check(!fs::exists(root / "handed") && !fs::exists(root / "handed.refused") &&
            !fs::exists(root / "game/half.txt"),
        "nothing of it is left behind");
  check(read(fs::path(game.saves) / "slot") == "handed",
        "its saves come with it");

  write(root / "saves/slot", "played on");
  fs::remove(root / "game/XMen2.exe");
  put_game(root / "handed/game", install_fixture::executable());
  write(root / "handed/saves/slot", "handed");
  game = x2::native::handed_game(root);
  check(!game.directory.empty() && read(root / "saves/slot") == "played on",
        "saves already there are kept");

  write(root / "handed/game/XMen2.exe", "another");
  game = x2::native::handed_game(root);
  check(!game.directory.empty() && fs::exists(root / "handed"),
        "a game it holds is left alone");

  fs::remove_all(root);
  return failures == 0 ? 0 : 1;
}
