#pragma once

#include "platform_socket.h"

namespace x2::native {

/* Press a key, or click, at the PORT's own UI layer rather than the guest's.
   See the .c: the game's input is injected into DirectInput and can never
   reach an SDL document. */
void control_ui_key_route(x2::native::Socket fd, const char *query);
void control_ui_click_route(x2::native::Socket fd, const char *query);
/* Turn the wheel over a window point: /ui/wheel?x=&y=&steps=, away from the
   player positive. */
void control_ui_wheel_route(x2::native::Socket fd, const char *query);
void control_ui_resize_route(x2::native::Socket fd, const char *query);
/* Type text at the host window, as the platform's text input delivers it. */
void control_ui_text_route(x2::native::Socket fd, const char *query);
/* The player coming back to the app from another one. Android's own event goes
   to SDL's event watchers and not to the queue; this one goes to both. */
void control_ui_background_route(x2::native::Socket fd);
void control_ui_foreground_route(x2::native::Socket fd);

} // namespace x2::native
