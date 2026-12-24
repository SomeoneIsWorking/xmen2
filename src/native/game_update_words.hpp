#ifndef X2_GAME_UPDATE_WORDS_HPP
#define X2_GAME_UPDATE_WORDS_HPP

#include "self_update/self_update.h"

#include <string>
#include <string_view>

/* What the Updates page says about the updater's state, and what choosing its
   row does then. */
namespace x2::native {

enum class GameUpdateAct { None, Check, Install, Restart };

struct GameUpdateWords {
  GameUpdateAct act = GameUpdateAct::None;
  /* The row's value: what choosing it does, or what is going on. */
  std::string value;
  /* The page's text under its rows, a paragraph a line. */
  std::string text;
  /* One line for the main menu; empty without a newer version. */
  std::string news;
};

/* `own` is this version. While a level is `playing`, nothing is installed or
   restarted. */
GameUpdateWords game_update_words(const self_update::Status &status,
                                  std::string_view own, bool playing);

} // namespace x2::native

#endif
