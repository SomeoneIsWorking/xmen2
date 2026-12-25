#include "handed_game.hpp"

#include "install_validation.h"

#include <android_port/handed_files.h>

#include <array>
#include <system_error>

namespace x2::native {
namespace {

namespace fs = std::filesystem;

constexpr const char *kGame = "game";
constexpr const char *kSaves = "saves";

/* Whether `game` is a usable install, XMen2.exe directly in it; `why` not. */
bool usable(const fs::path &game, std::string &why) {
  std::array<char, 512> reason{};
  if (install_validate_executable((game / "XMen2.exe").string().c_str(),
                                  reason.data(), reason.size())) {
    return true;
  }
  why = reason.data();
  return false;
}

} // namespace

HandedGame handed_game(const fs::path &external) {
  HandedGame result;
  result.saves = (external / kSaves).string();
  std::string why;
  std::error_code status;
  if (fs::is_directory(external / kGame, status) &&
      usable(external / kGame, why)) {
    result.directory = (external / kGame).string();
    return result;
  }
  const android_port::HandedFiles handed(external);
  if (!handed.waiting()) {
    return result;
  }
  if (!usable(handed.folder() / kGame, result.refusal)) {
    handed.refuse(result.refusal);
    return result;
  }
  /* What is left of a game that no longer works would stop the move. */
  fs::remove_all(external / kGame, status);
  if (!handed.take(kGame, external / kGame, result.refusal)) {
    handed.refuse(result.refusal);
    return result;
  }
  if (fs::is_directory(handed.folder() / kSaves, status) &&
      !fs::exists(external / kSaves, status) &&
      !handed.take(kSaves, external / kSaves, result.refusal)) {
    handed.refuse(result.refusal);
    return result;
  }
  handed.done();
  result.directory = (external / kGame).string();
  return result;
}

} // namespace x2::native
