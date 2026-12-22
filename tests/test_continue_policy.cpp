#include "continue_policy.h"

#include <initializer_list>
#include <stdio.h>

static int checks;
static int failures;
#define CHECK(x)                                                               \
  do {                                                                         \
    checks++;                                                                  \
    if (!(x)) {                                                                \
      failures++;                                                              \
      fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #x);  \
    }                                                                          \
  } while (0)

int main(void) {
  x2::save::ContinueMenuPlan plan;
  x2::save::ContinueTransaction transaction = {0};
  unsigned slot = 99u;
  unsigned i;

  using Text = x2::save::MainMenuText;
  const auto rows = [&](int has_save, int has_lan_game,
                        std::initializer_list<Text> expected) {
    x2::save::continue_menu_plan(has_save, has_lan_game, &plan);
    CHECK(plan.rows == expected.size());
    i = 0;
    for (const Text text : expected)
      CHECK(plan.text[i++] == text);
    CHECK(plan.text[plan.danger_row] == Text::DangerRoom);
    CHECK(plan.text[plan.online_row] == Text::PlayOnline);
    CHECK(plan.command_source[plan.online_row] == 5u);
  };

  rows(0, 0,
       {Text::NewGame, Text::LoadGame, Text::DangerRoom, Text::Review,
        Text::Options, Text::PlayOnline});
  for (i = 0; i < plan.rows; i++)
    CHECK(plan.command_source[i] == i);

  rows(1, 0,
       {Text::Continue, Text::NewGame, Text::LoadGame, Text::DangerRoom,
        Text::Review, Text::Options, Text::PlayOnline});
  for (i = 0; i < plan.rows; i++)
    CHECK(plan.command_source[i] ==
          (i ? i - 1u : x2::save::kMenuCommandContinue));

  rows(0, 1,
       {Text::JoinLan, Text::NewGame, Text::LoadGame, Text::DangerRoom,
        Text::Review, Text::Options, Text::PlayOnline});
  CHECK(plan.command_source[0] == x2::save::kMenuCommandJoinLan);

  /* With both, Review makes room. */
  rows(1, 1,
       {Text::JoinLan, Text::Continue, Text::NewGame, Text::LoadGame,
        Text::DangerRoom, Text::Options, Text::PlayOnline});
  CHECK(plan.command_source[1] == x2::save::kMenuCommandContinue);

  CHECK(x2::save::continue_leaf_slot("autosave4.save", &slot) && slot == 0u);
  CHECK(!x2::save::continue_leaf_slot("autosave.save", &slot));
  CHECK(x2::save::continue_leaf_slot("saveslot0.save", &slot) && slot == 0u);
  CHECK(x2::save::continue_leaf_slot("saveslot9.save", &slot) && slot == 9u);
  CHECK(!x2::save::continue_leaf_slot("saveslot10.save", &slot));
  CHECK(!x2::save::continue_leaf_slot("../saveslot0.save", &slot));
  CHECK(!x2::save::continue_leaf_slot(NULL, &slot));
  CHECK(!x2::save::continue_leaf_slot("autosave0.save", NULL));

  /* Manual Load never arms native Continue's one-shot. */
  CHECK(!x2::save::continue_transaction_take_success_ack(&transaction, 3u, 1u));
  x2::save::continue_transaction_begin(&transaction);
  x2::save::continue_transaction_reader_result(&transaction, 0);
  CHECK(!x2::save::continue_transaction_take_success_ack(&transaction, 3u, 1u));
  x2::save::continue_transaction_begin(&transaction);
  x2::save::continue_transaction_reader_result(&transaction, 1);
  CHECK(!x2::save::continue_transaction_take_success_ack(&transaction, 3u, 0u));
  CHECK(!x2::save::continue_transaction_take_success_ack(&transaction, 3u, 1u));
  x2::save::continue_transaction_begin(&transaction);
  x2::save::continue_transaction_reader_result(&transaction, 1);
  CHECK(x2::save::continue_transaction_take_success_ack(&transaction, 3u, 1u));
  CHECK(!x2::save::continue_transaction_take_success_ack(&transaction, 3u, 1u));

  printf("continue_policy: %d checks, %d failures\n", checks, failures);
  return failures != 0;
}
