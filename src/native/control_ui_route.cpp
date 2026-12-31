/*
 * The control channel's two HOST-layer input routes.
 *
 * /key and /pad are injected into the game's own DirectInput poll; these
 * push SDL events into the window's queue, which is what the port's own
 * readers (a key binding's capture, the pointer path) see.
 */
#include "control_ui_route.h"

#include "control_command_bridge.h"
#include "control_http.h"
#include "control_query.h"
#include "event_pump.h"
#include "gpu_device.h"

#include <SDL3/SDL.h>

#include <stdlib.h>

#include <deque>
#include <string>

namespace x2::native {
namespace {

/* SDL keeps a pushed text event's pointer, not its text: what was typed
   lives as long as the channel. */
std::deque<std::string> g_typed;

struct WindowSize {
  int width;
  int height;
  bool done;
};

/* Runs at the guest input poll, on the thread that owns the window. */
void resize_on_guest_thread(void *context) {
  auto *size = static_cast<WindowSize *>(context);
  int count = 0;
  SDL_Window **windows = SDL_GetWindows(&count);
  size->done =
      count > 0 && SDL_SetWindowSize(windows[0], size->width, size->height);
  SDL_free(static_cast<void *>(windows));
}

} // namespace

/*
 * Press a key at the window: a down and an up pushed into SDL's queue, the
 * cross-thread way in, landing where the window's own presses do.
 */
void control_ui_key_route(x2::native::Socket fd, const char *query) {
  char name[32] = "";
  SDL_Keycode key;
  SDL_Event event;
  Uint64 now;

  if (!control_query_arg(query, "name", name, sizeof name) || !name[0]) {
    control_reply_text(fd, 400, "Bad Request",
                       "no key named. Use /ui/key?name=Return.\n"
                       "Names are SDL key names: Tab, Return, Escape,\n"
                       "Up, Down, Left, Right, Space ...\n");
    return;
  }
  key = SDL_GetKeyFromName(name);
  if (key == SDLK_UNKNOWN) {
    control_reply_text(fd, 400, "Bad Request",
                       "SDL does not know a key named \"%s\".\n", name);
    return;
  }
  now = SDL_GetTicksNS();
  SDL_zero(event);
  event.key.type = SDL_EVENT_KEY_DOWN;
  event.key.timestamp = now;
  event.key.key = key;
  event.key.scancode = SDL_GetScancodeFromKey(key, &event.key.mod);
  event.key.down = true;
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the press: %s\n", SDL_GetError());
    return;
  }
  event.key.type = SDL_EVENT_KEY_UP;
  event.key.timestamp = now + 1u;
  event.key.down = false;
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "the press was delivered but SDL refused the "
                       "release: %s\n",
                       SDL_GetError());
    return;
  }
  control_reply_text(fd, 200, "OK",
                     "pushed host \"%s\" (down and up) at frame %lu\n", name,
                     gpu_frames_presented());
}

/* Give the window another size, in the display's points, as a player who drags
   its edge does. */
void control_ui_resize_route(x2::native::Socket fd, const char *query) {
  char ws[16] = "", hs[16] = "";
  WindowSize size{};

  if (control_query_arg(query, "w", ws, sizeof ws) &&
      control_query_arg(query, "h", hs, sizeof hs)) {
    size = {atoi(ws), atoi(hs), false};
  }
  if (size.width <= 0 || size.height <= 0) {
    control_reply_text(fd, 400, "Bad Request",
                       "no size given. Use /ui/resize?w=1500&h=840.\n");
    return;
  }
  if (control_command_guest_read(resize_on_guest_thread, &size) < 0) {
    control_reply_text(fd, 504, "Gateway Timeout",
                       "the guest did not reach an input poll within 10s\n");
    return;
  }
  if (!size.done) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "the window refused the size\n");
    return;
  }
  control_reply_text(fd, 200, "OK", "the window is asked to be %dx%d\n",
                     size.width, size.height);
}

/*
 * Click at the window: a pointer move, press and release in SDL's queue, or
 * the press and the release as two requests, for a menu that ignores a click
 * shorter than a frame, or one released in the frame the pointer moves in.
 */
void control_ui_click_route(x2::native::Socket fd, const char *query) {
  char xs[16] = "", ys[16] = "", phase[8] = "";
  SDL_Event event;
  Uint64 now;
  float x, y;

  control_query_arg(query, "phase", phase, sizeof phase);
  const bool presses = strcmp(phase, "up") != 0;
  const bool releases = strcmp(phase, "down") != 0;
  if (!control_query_arg(query, "x", xs, sizeof xs) ||
      !control_query_arg(query, "y", ys, sizeof ys)) {
    control_reply_text(fd, 400, "Bad Request",
                       "no point given. Use /ui/click?x=279&y=97.\n"
                       "Coordinates are window pixels, the same frame a "
                       "/screenshot is in.\n");
    return;
  }
  x = (float)atof(xs);
  y = (float)atof(ys);
  now = SDL_GetTicksNS();
  SDL_zero(event);
  event.motion.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.timestamp = now;
  event.motion.which = SDL_TOUCH_MOUSEID + 1u; /* not the touch synthetic */
  event.motion.x = x;
  event.motion.y = y;
  if (presses && !SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the pointer move: %s\n", SDL_GetError());
    return;
  }
  SDL_zero(event);
  event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.timestamp = now + 1u;
  event.button.which = SDL_TOUCH_MOUSEID + 1u;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.down = true;
  event.button.clicks = 1;
  event.button.x = x;
  event.button.y = y;
  if (presses && !SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the press: %s\n", SDL_GetError());
    return;
  }
  event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.timestamp = now + 2u;
  event.button.down = false;
  if (releases && !SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "the press was delivered but SDL refused the "
                       "release: %s\n",
                       SDL_GetError());
    return;
  }
  control_reply_text(fd, 200, "OK", "clicked host (%.0f, %.0f) at frame %lu\n",
                     (double)x, (double)y, gpu_frames_presented());
}

void control_ui_wheel_route(x2::native::Socket fd, const char *query) {
  char xs[16] = "", ys[16] = "", steps[16] = "";
  SDL_Event event;

  if (!control_query_arg(query, "x", xs, sizeof xs) ||
      !control_query_arg(query, "y", ys, sizeof ys) ||
      !control_query_arg(query, "steps", steps, sizeof steps) ||
      atoi(steps) == 0) {
    control_reply_text(fd, 400, "Bad Request",
                       "use /ui/wheel?x=279&y=97&steps=1 (away from the "
                       "player) or steps=-1.\n");
    return;
  }
  SDL_zero(event);
  event.motion.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.timestamp = SDL_GetTicksNS();
  event.motion.which = SDL_TOUCH_MOUSEID + 1u; /* not the touch synthetic */
  event.motion.x = (float)atof(xs);
  event.motion.y = (float)atof(ys);
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the pointer move: %s\n", SDL_GetError());
    return;
  }
  SDL_zero(event);
  event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
  event.wheel.timestamp = SDL_GetTicksNS();
  event.wheel.which = SDL_TOUCH_MOUSEID + 1u; /* not the touch synthetic */
  event.wheel.integer_y = atoi(steps);
  event.wheel.y = (float)event.wheel.integer_y;
  event.wheel.mouse_x = (float)atof(xs);
  event.wheel.mouse_y = (float)atof(ys);
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the wheel: %s\n", SDL_GetError());
    return;
  }
  control_reply_text(fd, 200, "OK", "turned the wheel by %d\n",
                     (int)event.wheel.integer_y);
}

/*
 * Type at the HOST window: one SDL text event, the one a keyboard or a
 * phone's screen keyboard sends. It reaches the game only while the
 * platform's text input is on.
 */
void control_ui_text_route(x2::native::Socket fd, const char *query) {
  char text[128] = "";
  SDL_Event event;

  if (!control_query_arg(query, "text", text, sizeof text) || !text[0]) {
    control_reply_text(fd, 400, "Bad Request",
                       "no text given. Use /ui/text?text=Logan.\n");
    return;
  }
  g_typed.emplace_back(text);
  SDL_zero(event);
  event.text.type = SDL_EVENT_TEXT_INPUT;
  event.text.timestamp = SDL_GetTicksNS();
  event.text.text = g_typed.back().c_str();
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the text: %s\n", SDL_GetError());
    return;
  }
  control_reply_text(fd, 200, "OK", "typed \"%s\" at frame %lu\n", text,
                     gpu_frames_presented());
}

void control_ui_background_route(x2::native::Socket fd) {
  event_pump_leave();
  control_reply_text(fd, 200, "OK", "leaving at frame %lu\n",
                     gpu_frames_presented());
}

void control_ui_foreground_route(x2::native::Socket fd) {
  SDL_Event event;
  SDL_zero(event);
  event.common.type = SDL_EVENT_DID_ENTER_FOREGROUND;
  event.common.timestamp = SDL_GetTicksNS();
  if (!SDL_PushEvent(&event)) {
    control_reply_text(fd, 503, "Service Unavailable",
                       "SDL refused the return to the foreground: %s\n",
                       SDL_GetError());
    return;
  }
  control_reply_text(fd, 200, "OK", "back in the foreground at frame %lu\n",
                     gpu_frames_presented());
}

} // namespace x2::native
