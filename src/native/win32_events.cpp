#include "win32_events.h"
#include "../diagnostics/bug_report_session.hpp"
#include "event_pump.h"
#include "kept_objects.h"
#include "x2_log.h"

#include "stdcall_import.h"
#include "win32_mouse.h"
#include "win32_pointer.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "../input/binding_capture.hpp"
#include "../input/driven_menus.hpp"
#include "../input/revive_prompt.hpp"
#include "../input/touch_runtime.h"
#include "d3d8_drawcall.h"
#include "dsound_mixer.h"
#include "game_update.hpp"
#include "live_resolution.h"
#include "port_option_rows.hpp"
#include "touch_menu_source.hpp"

#include <SDL3/SDL.h>
#include <deque>
#include <optional>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

SDL_Window *g_window;
static uint32_t g_hwnd;
static uint32_t g_registered_wndproc;
static uint32_t g_wndproc;
X2_KEEP(g_registered_wndproc, g_wndproc);
static int g_hidden;
/* Track only a hide performed by this bridge. A hidden/detached test window
   must not impose a cursor state, but it must undo a hide it previously
   owned before giving the desktop back. */
static int g_cursor_hidden;
static x2::native::Win32Mouse g_mouse;
X2_KEEP(g_mouse);
/* Characters typed while text input is on, not yet handed to the game. */
std::deque<std::uint8_t> g_typed;

static void set_cursor_visible(int visible) {
  int applied = visible ? SDL_ShowCursor() : SDL_HideCursor();

  if (applied)
    return;
  x2_log_error("win32 events: SDL could not %s the OS cursor: %s\n",
               visible ? "show" : "hide", SDL_GetError());
  abort();
}

static void apply_cursor_policy(void) {
  int show;

  if (!g_window || g_hidden) {
    if (g_cursor_hidden) {
      set_cursor_visible(1);
      g_cursor_hidden = 0;
    }
    return;
  }
  show = x2::native::win32_mouse_os_cursor_visible(&g_mouse);
  if (show && g_cursor_hidden) {
    set_cursor_visible(1);
    g_cursor_hidden = 0;
  } else if (!show && !g_cursor_hidden) {
    set_cursor_visible(0);
    g_cursor_hidden = 1;
  }
}

} // namespace

namespace x2::native {

void win32_events_window(SDL_Window *window, uint32_t hwnd, int hidden) {
  if (!window) {
    x2::input::touch_runtime_cancel();
    x2::native::win32_pointer_window(NULL);
    x2::native::win32_mouse_window_state(&g_mouse, 0, 0, 0);
    apply_cursor_policy();
    g_window = NULL;
    g_hwnd = 0;
    return;
  }

  g_window = window;
  x2::native::win32_pointer_window(window);
  x2::input::touch_runtime_window(window);
  g_hwnd = hwnd;
  g_hidden = hidden != 0;
  {
    SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    x2::native::win32_mouse_window_state(
        &g_mouse, hidden, (flags & SDL_WINDOW_INPUT_FOCUS) != 0u,
        (flags & SDL_WINDOW_MOUSE_FOCUS) != 0u);
  }
  apply_cursor_policy();
}

void win32_events_hide_window(int hidden) {
  g_hidden = hidden != 0;
  x2::native::win32_mouse_window_state(&g_mouse, hidden, g_mouse.window_focused,
                                       g_mouse.pointer_inside);
  apply_cursor_policy();
}

void win32_events_register_wndproc(uint32_t wndproc) {
  g_registered_wndproc = wndproc;
}

uint32_t win32_events_registered_wndproc() { return g_registered_wndproc; }

uint32_t win32_events_hwnd() { return g_hwnd; }

void win32_events_set_wndproc(uint32_t wndproc) { g_wndproc = wndproc; }

void win32_events_text_input(bool on) {
  if (!g_window || SDL_TextInputActive(g_window) == on) {
    return;
  }
  g_typed.clear();
  if (!(on ? SDL_StartTextInput(g_window) : SDL_StopTextInput(g_window))) {
    x2_log_error("win32 events: SDL could not %s text input: %s\n",
                 on ? "start" : "stop", SDL_GetError());
  }
}

bool win32_events_text_input_on() {
  return g_window && SDL_TextInputActive(g_window);
}

std::optional<std::uint8_t> win32_events_take_char() {
  if (g_typed.empty()) {
    return std::nullopt;
  }
  const std::uint8_t code = g_typed.front();
  g_typed.pop_front();
  return code;
}

void win32_events_modal(int visible) {
  x2::native::win32_mouse_modal(&g_mouse, visible);
  apply_cursor_policy();
}

int win32_events_guest_show_cursor(int show) {
  return x2::native::win32_mouse_guest_show_cursor(&g_mouse, show);
}

int win32_events_client_to_screen(int32_t *x, int32_t *y) {
  return x2::native::win32_pointer_client_to_screen(x, y);
}

int win32_events_screen_to_client(int32_t *x, int32_t *y) {
  return x2::native::win32_pointer_screen_to_client(x, y);
}

int win32_events_get_cursor_pos(int32_t *x, int32_t *y) {
  return x2::native::win32_pointer_get_cursor_pos(x, y);
}

int win32_events_set_cursor_pos(int32_t x, int32_t y) {
  return x2::native::win32_pointer_set_cursor_pos(x, y);
}

} // namespace x2::native

namespace {

static void put_msg(uint32_t p, const x2::native::Win32Message *message) {
  if (!p)
    return;
  WR32(p + 0u, message->hwnd);
  WR32(p + 4u, message->message);
  WR32(p + 8u, message->wparam);
  WR32(p + 12u, message->lparam);
  WR32(p + 16u, message->time);
  WR32(p + 20u, (uint32_t)message->screen_x);
  WR32(p + 24u, (uint32_t)message->screen_y);
}

static void post_message_or_abort(const x2::native::Win32Message *message,
                                  const char *kind) {
  if (x2::native::win32_message_post(&g_mouse, message))
    return;
  x2_log_error("win32 events: ordered queue filled while posting %s; "
               "refusing to discard input\n",
               kind);
  abort();
}

static void post_activation(int active, uint64_t timestamp) {
  x2::native::Win32Message message;

  memset(&message, 0, sizeof message);
  message.hwnd = g_hwnd;
  message.message = x2::native::kWmActivate;
  message.wparam = active ? x2::native::kWaActive : x2::native::kWaInactive;
  message.time = (uint32_t)(timestamp / 1000000u);
  post_message_or_abort(&message, "WM_ACTIVATE");
}

/* The game's text entry takes ASCII: a byte of a multi-byte character is
   not one. */
static void type_text(const char *text) {
  for (const char *at = text; *at; ++at) {
    const auto byte = (unsigned char)*at;
    if (byte >= 0x20u && byte < 0x7fu) {
      g_typed.push_back(byte);
    }
  }
}

/* Return, Escape and Backspace are characters to Win32 but keys to SDL. */
static uint32_t key_char(SDL_Keycode key) {
  if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
    return 0x0du;
  }
  if (key == SDLK_ESCAPE) {
    return 0x1bu;
  }
  if (key == SDLK_BACKSPACE) {
    return 0x08u;
  }
  return 0u;
}

static void pump_sdl(void) {
  SDL_Event event;
  x2::native::event_pump();

  /* A report holds here, at the main thread's message pump, until the
     player saves or cancels it. */
  x2::diagnostics::bug_report_session().at_message_pump(g_window);
  x2::input::touch_runtime_ready_pad();
  x2::native::refresh_touch_menu();
  while (x2::native::event_pump_next(&event)) {
    if (event.type == SDL_EVENT_QUIT ||
        event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      if (!x2::native::win32_message_post_quit(&g_mouse)) {
        x2_log_error("win32 events: ordered queue filled while "
                     "posting WM_QUIT\n");
        abort();
      }
      continue;
    }

    if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
      x2::native::win32_mouse_window_state(&g_mouse, g_hidden, 1,
                                           g_mouse.pointer_inside);
      post_activation(1, event.window.timestamp);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      x2::native::win32_mouse_window_state(&g_mouse, g_hidden, 0,
                                           g_mouse.pointer_inside);
      post_activation(0, event.window.timestamp);
    } else if (event.type == SDL_EVENT_WINDOW_MOUSE_ENTER) {
      x2::native::win32_mouse_window_state(&g_mouse, g_hidden,
                                           g_mouse.window_focused, 1);
    } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
      x2::native::win32_mouse_window_state(&g_mouse, g_hidden,
                                           g_mouse.window_focused, 0);
    } else if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
      x2::presentation::live_resolution_note_surface(SDL_GetTicks());
    }
    /* Before the overlay's own gate and before the UI can consume the
       event: which device the player is using is a fact about every event,
       and the answer decides whether the overlay is drawn at all. */
    x2::input::touch_runtime_note_source(&event);
    x2::input::touch_runtime_lifecycle_event(&event);

    if (x2::input::binding_capture_event(event)) {
      x2::input::touch_runtime_cancel();
      continue;
    }
    /* Releases still pass, so nothing pressed before stays down. */
    if (x2::input::menus_driven() &&
        (event.type == SDL_EVENT_MOUSE_MOTION ||
         event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
         event.type == SDL_EVENT_MOUSE_WHEEL ||
         event.type == SDL_EVENT_FINGER_DOWN)) {
      continue;
    }
    if (x2::input::revive_prompt_event(event)) {
      continue;
    }
    int touch_handled = x2::input::touch_runtime_event(&event);
    if (touch_handled) {
      continue;
    }
    if (event.type == SDL_EVENT_MOUSE_MOTION ||
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
        event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
        event.type == SDL_EVENT_MOUSE_WHEEL) {
      x2::native::win32_pointer_translate_mouse(&event, &g_mouse, g_hwnd);
    } else if (event.type == SDL_EVENT_TEXT_INPUT) {
      type_text(event.text.text);
    } else if (event.type == SDL_EVENT_KEY_DOWN && g_window &&
               SDL_TextInputActive(g_window) && key_char(event.key.key)) {
      g_typed.push_back(key_char(event.key.key));
    } else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
      static int told;
      if (!told++)
        x2_log_error("win32 events: event loop receives keys "
                     "(first 0x%08x); F9 arms the frame table\n",
                     (unsigned)event.key.key);
      if (event.key.key == SDLK_F9)
        d3d8_frame_table_arm();
      /* F8, not the shared ports' B: retail binds B to BindPower, and the
         game binds no F8. */
      if (event.key.key == SDLK_F8)
        x2::diagnostics::bug_report_session().request();
    }
    apply_cursor_policy();
  }

  apply_cursor_policy();
  x2::presentation::live_resolution_follow_surface(g_window, SDL_GetTicks());
  x2::native::port_options_service(g_window);
  x2::native::game_update_service();
  x2::native::dsound_mixer_reopen_after_return();
}

} // namespace

void imp_USER32_PeekMessageA(CPU *C) {
  x2::native::Win32Message message;

  pump_sdl();
  if (x2::native::win32_message_take(&g_mouse, A(1), A(2), A(3),
                                     (A(4) & 1u) != 0u, &message)) {
    put_msg(A(0), &message);
    ret_std(C, 1, 5);
    return;
  }
  ret_std(C, 0, 5);
}

void imp_USER32_GetMessageA(CPU *C) {
  x2::native::Win32Message message;

  for (;;) {
    pump_sdl();
    if (x2::native::win32_message_take(&g_mouse, A(1), A(2), A(3), 1, &message))
      break;
    SDL_Delay(1);
  }
  put_msg(A(0), &message);
  ret_std(C, message.message == x2::native::kWmQuit ? 0u : 1u, 4);
}

void imp_USER32_TranslateMessage(CPU *C) { ret_std(C, 0, 1); }

void imp_USER32_DispatchMessageA(CPU *C) {
  uint32_t p = A(0);
  CPU call;

  if (!p || !g_wndproc) {
    ret_std(C, 0, 1);
    return;
  }
  call = *C;
  call.reg[kX86pEsp] -= 16u;
  WR32(call.reg[kX86pEsp] + 0u, RD32(p + 0u));
  WR32(call.reg[kX86pEsp] + 4u, RD32(p + 4u));
  WR32(call.reg[kX86pEsp] + 8u, RD32(p + 8u));
  WR32(call.reg[kX86pEsp] + 12u, RD32(p + 12u));
  x86_guest_call_args(&call, g_wndproc, 16u);
  ret_std(C, call.reg[kX86pEax], 1);
}
