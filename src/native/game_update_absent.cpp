#include "game_update.hpp"

/* Android's store or installer and the browser bring new versions. */
namespace x2::native {

std::optional<int> game_update_startup(int, char **) { return std::nullopt; }
void game_update_begin() {}
void game_update_service() {}
const char *game_update_own_version() { return ""; }
bool game_update_offered() { return false; }
std::string game_update_value() { return {}; }
std::string game_update_page_text() { return {}; }
std::string game_update_news() { return {}; }
void game_update_choose() {}

} // namespace x2::native
