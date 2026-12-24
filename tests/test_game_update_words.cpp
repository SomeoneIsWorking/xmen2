/* What the Updates page says and does in each state of the updater. */
#include "game_update_words.hpp"

#include <cstdio>
#include <cstdlib>

using self_update::Status;
using self_update::Step;
using x2::native::game_update_words;
using x2::native::GameUpdateAct;
using x2::native::GameUpdateWords;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

static Status found(Step step) {
  Status status;
  status.step = step;
  status.newest = "1.1.0";
  status.notes = "- One thing\n";
  status.installable = true;
  return status;
}

static bool says(const GameUpdateWords &words, const char *text) {
  return words.text.find(text) != std::string::npos;
}

int main() {
  GameUpdateWords words = game_update_words({}, "1.0.0", false);
  CHECK(words.act == GameUpdateAct::Check && words.news.empty() &&
        says(words, "version 1.0.0"));

  words = game_update_words(found(Step::Available), "1.0.0", false);
  CHECK(words.act == GameUpdateAct::Install && words.value == "Install 1.1.0" &&
        words.news == "Version 1.1.0 is out" && says(words, "- One thing"));

  /* Nothing is replaced or closed under a player in a level. */
  for (const Step step : {Step::Available, Step::Ready, Step::Failed}) {
    words = game_update_words(found(step), "1.0.0", true);
    CHECK(words.act == GameUpdateAct::None &&
          words.value == "In the Main Menu");
  }

  Status fixed = found(Step::Available);
  fixed.installable = false;
  fixed.not_installable = "the folder cannot be written";
  words = game_update_words(fixed, "1.0.0", false);
  CHECK(words.act == GameUpdateAct::Check &&
        says(words, "the folder cannot be written"));

  Status half = found(Step::Downloading);
  half.fraction = 0.504;
  words = game_update_words(half, "1.0.0", false);
  CHECK(words.act == GameUpdateAct::None && words.value == "Downloading 50%");

  words = game_update_words(found(Step::Ready), "1.0.0", false);
  CHECK(words.act == GameUpdateAct::Restart);

  Status unasked;
  unasked.step = Step::Failed;
  unasked.error = "no connection";
  words = game_update_words(unasked, "1.0.0", false);
  CHECK(words.act == GameUpdateAct::Check && says(words, "no connection"));

  Status back;
  back.returned_from = "1.1.0";
  words = game_update_words(back, "1.0.0", false);
  CHECK(says(words, "1.1.0 did not start"));

  Status current = found(Step::Current);
  current.newest = "1.0.0";
  words = game_update_words(current, "1.0.0", false);
  CHECK(words.news.empty() && words.value == "Up to Date");
  std::puts("game_update_words: ok");
  return 0;
}
