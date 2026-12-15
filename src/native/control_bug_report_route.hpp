#pragma once

#include "platform_socket.h"

namespace x2::control {

/* GET /bugreport: the in-game bug report's state, as JSON. With open=1 it
   asks for a report (as F8 does); while the form is open, summary= and
   description= fill it, and save=1 or cancel=1 close it. Answers at once:
   none of this waits for the guest, which is held while the form is open. */
void bug_report_route(x2::native::Socket fd, const char *query);

} // namespace x2::control
