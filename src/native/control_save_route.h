#pragma once

#include "platform_socket.h"

namespace x2::native {

void control_save_route(Socket fd);
/* Suspends the game; it goes on at the next start. */
void control_suspend_route(Socket fd);

} // namespace x2::native
