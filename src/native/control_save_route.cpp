#include "control_save_route.h"

#include "control.h"
#include "control_command_bridge.h"
#include "suspended_game.h"

#include <chrono>
#include <future>
#include <memory>
#include <string>

namespace x2::native {

void control_save_route(Socket fd) {
  char reason[192];
  const char *report;
  size_t report_size;
  const int result =
      control_command_save(&report, &report_size, reason, sizeof reason);
  if (result < 0) {
    control_reply_text(
        fd, 504, "Gateway Timeout",
        "the guest did not reach an input poll within 10s, so the "
        "save trace was not read. The run is stuck, still loading, "
        "or has not reached its input loop.\n");
  } else if (!result) {
    control_reply_text(fd, 409, "Conflict", "%s\n", reason);
  } else {
    control_reply_text(fd, 200, "OK", "%.*s", (int)report_size, report);
  }
}

void control_suspend_route(Socket fd) {
  auto answer = std::make_shared<std::promise<std::string>>();
  suspended_game_ask(
      [answer](const std::string &refused) { answer->set_value(refused); });
  auto refused = answer->get_future();
  if (refused.wait_for(std::chrono::seconds(20)) != std::future_status::ready) {
    control_reply_text(fd, 504, "Gateway Timeout",
                       "the game did not come to a frame's start\n");
  } else if (const std::string why = refused.get(); why.empty()) {
    control_reply_text(fd, 200, "OK", "suspended\n");
  } else {
    control_reply_text(fd, 409, "Conflict", "%s\n", why.c_str());
  }
}

} // namespace x2::native
