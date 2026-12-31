#pragma once

#include "platform_socket.h"

namespace x2::native {

void control_save_route(Socket fd);
/* path=FILE: writes the game there as a suspended one. */
void control_suspend_route(Socket fd, const char *query);

} // namespace x2::native
