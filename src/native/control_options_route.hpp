#ifndef X2_CONTROL_OPTIONS_ROUTE_HPP
#define X2_CONTROL_OPTIONS_ROUTE_HPP

#include "platform_socket.h"

namespace x2::control {

/* GET /options?choose=KEY[&direction=-1]: what choosing that row of the shown
   Options does, done at the screen's next draw; a topic or a link opens its
   page. */
void options_route(x2::native::Socket fd, const char *query);

/* GET /mods: the mods and the page's text. ?add=PATH adds the file or folder
   as the system's file window's answer does. */
void mods_route(x2::native::Socket fd, const char *query);

} // namespace x2::control

#endif
