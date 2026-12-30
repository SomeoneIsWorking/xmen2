#include "control_bug_report_route.hpp"

#include "../diagnostics/bug_report_session.hpp"
#include "control.h"
#include "control_query.h"
#include "json_string.h"

#include <string>

namespace x2::control {

void bug_report_route(x2::native::Socket fd, const char *query) {
  x2::diagnostics::BugReportSession &session =
      x2::diagnostics::bug_report_session();
  char value[2048];
  if (control_query_arg(query, "open", value, sizeof value))
    session.request();
  const bool has_summary =
      control_query_arg(query, "summary", value, sizeof value) != 0;
  if (has_summary) {
    lucent::bug_report::PlayerText text;
    text.summary = value;
    if (control_query_arg(query, "description", value, sizeof value))
      text.description = value;
    session.post_text(std::move(text));
  }
  if (control_query_arg(query, "save", value, sizeof value))
    session.post_save();
  if (control_query_arg(query, "cancel", value, sizeof value))
    session.post_cancel();
  if (control_query_arg(query, "close", value, sizeof value))
    session.post_close();
  const x2::diagnostics::BugReportSession::Status status = session.status();
  const std::string body =
      "{\"state\":" + x2::native::json_string(status.state) +
      ",\"last_outcome\":" + x2::native::json_string(status.last_outcome) +
      ",\"last_saved\":" + x2::native::json_string(status.last_saved) + "}\n";
  control_reply_json(fd, 200, "OK", body.c_str(), body.size());
}

} // namespace x2::control
