#ifndef X2_GAME_UPDATE_HPP
#define X2_GAME_UPDATE_HPP

#include <optional>
#include <string>

/* The game's own updates, through the shared self-update module: found on the
   project's release page, installed and started when the player asks for it on
   the Updates page of Options. Desktop builds only; in the others nothing is
   offered (game_update_absent.cpp). */
namespace x2::native {

/* The first call of main. A value is an exit code to return at once: this
   process was a step of an update. */
std::optional<int> game_update_startup(int argc, char **argv);
/* Settings and runtime CVars are read: looks for a new version, when the
   player lets it. */
void game_update_begin();
/* The event pump, once a pass: the game runs, so this version works; and the
   restart into a version that became ready while its page was open. */
void game_update_service();

/* This build's release, or empty when it is none. */
const char *game_update_own_version();
/* Whether Options has the Updates page: not where a launcher brings new
   versions. */
bool game_update_offered();
/* The update row's value, and the text under the page's rows. */
std::string game_update_value();
/* For each draw of the page, which this is told by. */
std::string game_update_page_text();
/* One line for the main menu, or empty. */
std::string game_update_news();
/* The player chose the update row. */
void game_update_choose();

} // namespace x2::native

#endif
