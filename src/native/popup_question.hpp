#ifndef X2_POPUP_QUESTION_HPP
#define X2_POPUP_QUESTION_HPP

#include "x86rt.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

/* A question of the port in the game's own popup (CPopupDialog), which stops
   the level as the extraction point's does, is drawn as every popup is and is
   answered by a click or a tap on an entry; a device answers through focus()
   and close(). One at a time, on the guest thread. */
namespace x2::native::popup_question {

/* A popup of the game or of the port is up. */
bool any_up(const CPU &cpu);
/* False when a popup is up already or the game has none yet. */
bool open(const CPU &cpu, std::string_view title,
          std::span<const std::string> entries);
/* The entry that is lit while the question is up. */
int selected(const CPU &cpu);
/* The one that was lit when the last popup closed: a tap or click's answer. */
int chosen();
void focus(const CPU &cpu, int entry);
void close(const CPU &cpu);

} // namespace x2::native::popup_question

#endif
