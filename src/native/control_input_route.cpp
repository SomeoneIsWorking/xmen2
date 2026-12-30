/*
 * The control channel's routes that DRIVE the game's input.
 *
 * A key, a pad button, a contact on the screen, and which player owns a pad:
 * four ways of answering "press this" from outside the process, kept together
 * because they are one responsibility and kept apart from the routes that
 * only READ the run.
 *
 * None of them touches guest state. The guest is single-threaded under a
 * cooperative scheduler, and reaching into its input table from the server
 * thread is exactly the race nobody can reproduce, so each route parses a
 * request, hands it to the thread that owns guest input through
 * control_command_bridge.h, and reports what came back.
 */
#include "control_input_route.h"

#include "../input/gameplay_control.h"
#include "../input/touch_inject.h"
#include "../input/touch_runtime.h"
#include "control_command_bridge.h"
#include "control_http.h"
#include "control_query.h"
#include "dinput_pad.h"
#include "dinput_system.h"
#include "gpu_device.h"
#include "hud_draw_runtime.h"
#include "hud_minimap.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { REASON_BYTES = 192 };

/*
 * One shape of answer for every route here.
 *
 * A timeout and a refusal are different facts -- "the run never got to the
 * point of reading this" against "it was read and rejected" -- and a reader
 * chasing "nothing happened" needs them apart. Saying so once means no route
 * can drift into reporting one as the other.
 */
namespace {
int delivered(x2::native::Socket fd, int outcome, const char *reason,
              const char *timeout_text) {
  if (outcome < 0) {
    control_reply_text(fd, 504, "Gateway Timeout", "%s", timeout_text);
    return 0;
  }
  if (!outcome) {
    control_reply_text(fd, 409, "Conflict", "%s\n", reason);
    return 0;
  }
  return 1;
}
} // namespace

namespace x2::native {

void control_route_key(x2::native::Socket fd, const char *query) {
  char name[32] = "", hold[16] = "", reason[REASON_BYTES] = "";
  double held;
  int outcome;

  if (!control_query_arg(query, "name", name, sizeof name) || !name[0]) {
    control_reply_text(
        fd, 400, "Bad Request",
        "no key named. Use /key?name=Return[&hold=0.3].\n"
        "Names are SDL scancode names: Return, Escape, Up, Down,\n"
        "Left, Right, Space, A, 1, F1 ...\n");
    return;
  }
  held = control_query_arg(query, "hold", hold, sizeof hold) ? atof(hold) : 0.0;
  outcome = control_command_key(name, held, reason, sizeof reason);
  if (!delivered(fd, outcome, reason,
                 "the guest did not poll its keyboard within 5s, so the key "
                 "was NOT pressed.\nThat is a statement about the RUN, not "
                 "about this channel: the game is stuck, still loading, or "
                 "has not reached its input loop.\n")) {
    return;
  }
  control_reply_text(fd, 200, "OK", "pressed \"%s\" for %.2fs at frame %lu\n",
                     name, held > 0.0 ? held : 0.30, gpu_frames_presented());
}

void control_route_pad(x2::native::Socket fd, const char *query) {
  char what[32] = "", hold[16] = "", value[16] = "", reason[REASON_BYTES] = "";
  int outcome;

  if (!control_query_arg(query, "button", what, sizeof what) &&
      !control_query_arg(query, "axis", what, sizeof what)) {
    control_reply_text(
        fd, 400, "Bad Request",
        "no button or axis named.\n"
        "  /pad?button=a[&hold=0.3]\n"
        "  /pad?axis=leftx&value=-1[&hold=0.5]\n"
        "Buttons: a b x y back start leftstick rightstick "
        "leftshoulder rightshoulder\n"
        "D-pad: up down left right, held like a button\n"
        "Axes: leftx lefty rightx righty lefttrigger righttrigger, "
        "value -1..1\n");
    return;
  }
  outcome = control_command_pad(
      what,
      control_query_arg(query, "value", value, sizeof value) ? atof(value)
                                                             : 1.0,
      control_query_arg(query, "hold", hold, sizeof hold) ? atof(hold) : 0.0,
      reason, sizeof reason);
  if (!delivered(fd, outcome, reason,
                 "the guest did not poll within 5s, so the pad was NOT "
                 "set.\n")) {
    return;
  }
  /* The reason carries the pad's own read-back: "the set was accepted" and
     "the reader can see it" are different layers, and one browser run lost a
     press between them 109,780 times without either saying so. */
  control_reply_text(fd, 200, "OK", "pad \"%s\" set at frame %lu -- %s\n", what,
                     gpu_frames_presented(), reason);
}

/*
 * PRESS THE SCREEN, WHERE A FINGER WOULD.
 *
 * A host with no touchscreen has no other way to reach the on-screen controls
 * or, on the screens that draw none, the retail GUI that a tap moves. The
 * alternative is deciding every contact before the run starts and reading the
 * log afterwards, and a script that drifts answers whatever screen it landed
 * on: two such runs were read as evidence before a file gate caught them.
 */
void control_route_touch(x2::native::Socket fd, const char *query) {
  static const char *const kPhases[] = {"down", "motion", "up", "cancel"};
  char x[16] = "", y[16] = "", phase[16] = "", id[8] = "",
       reason[REASON_BYTES] = "";
  double at_x, at_y;
  unsigned index;
  int outcome, finger;

  if (!control_query_arg(query, "x", x, sizeof x) ||
      !control_query_arg(query, "y", y, sizeof y)) {
    control_reply_text(fd, 400, "Bad Request",
                       "no contact position.\n"
                       "  /touch?x=0.5&y=0.9[&phase=down|motion|up|cancel]"
                       "[&finger=2]\n"
                       "x and y are fractions of the window, 0..1. The "
                       "default is a whole tap: press then release.\n");
    return;
  }
  finger = control_query_arg(query, "finger", id, sizeof id) ? atoi(id) : 1;
  at_x = atof(x);
  at_y = atof(y);
  if (at_x < 0.0 || at_x > 1.0 || at_y < 0.0 || at_y > 1.0) {
    control_reply_text(fd, 400, "Bad Request",
                       "x=%s y=%s is outside the window; both are fractions "
                       "of it, 0..1\n",
                       x, y);
    return;
  }

  if (!control_query_arg(query, "phase", phase, sizeof phase)) {
    /* A tap is two events. A caller that sent only the press would leave a
       finger down on the screen for the rest of the run, so the default sends
       both and says which half failed if one does. */
    outcome = control_command_touch(
        finger, at_x, at_y, static_cast<int>(x2::input::TouchPhase::Down),
        reason, sizeof reason);
    if (!delivered(fd, outcome, reason,
                   "the guest did not pump within 5s, so the press was NOT "
                   "delivered\n")) {
      return;
    }
    outcome = control_command_touch(finger, at_x, at_y,
                                    static_cast<int>(x2::input::TouchPhase::Up),
                                    reason, sizeof reason);
    if (outcome <= 0) {
      control_reply_text(fd, 409, "Conflict",
                         "the press was routed but the RELEASE was not, so a "
                         "finger is still down: %s\n",
                         outcome < 0 ? "the guest stopped pumping" : reason);
      return;
    }
    control_reply_text(fd, 200, "OK",
                       "tapped %s,%s at frame %lu -- press and release "
                       "routed\n",
                       x, y, gpu_frames_presented());
    return;
  }

  for (index = 0; index < sizeof kPhases / sizeof kPhases[0]; index++) {
    if (!strcmp(phase, kPhases[index])) {
      break;
    }
  }
  if (index >= sizeof kPhases / sizeof kPhases[0]) {
    control_reply_text(fd, 400, "Bad Request",
                       "no such phase \"%s\"; use down, motion, up or cancel\n",
                       phase);
    return;
  }
  outcome = control_command_touch(finger, at_x, at_y, (int)index, reason,
                                  sizeof reason);
  if (!delivered(fd, outcome, reason,
                 "the guest did not pump within 5s, so the contact was NOT "
                 "delivered\n")) {
    return;
  }
  control_reply_text(fd, 200, "OK", "%s at %s,%s, frame %lu -- %s\n", phase, x,
                     y, gpu_frames_presented(), reason);
}

void control_route_assignment(x2::native::Socket fd, const char *query) {
  char player[8] = "", pad[8] = "", clear[8] = "", reason[REASON_BYTES] = "";
  int player_number, pad_number, outcome;
  double target;

  if (!control_query_arg(query, "player", player, sizeof player) ||
      !bounded_number(player, 1, 4, &player_number)) {
    control_reply_text(fd, 400, "Bad Request",
                       "use /assignment?player=1..4&pad=N or &clear=1\n");
    return;
  }
  if (control_query_arg(query, "clear", clear, sizeof clear) && atoi(clear)) {
    target = -1.0;
  } else if (control_query_arg(query, "pad", pad, sizeof pad) &&
             bounded_number(pad, 0, DINPUT_PAD_MAX - 1, &pad_number)) {
    target = (double)pad_number;
  } else {
    control_reply_text(fd, 400, "Bad Request",
                       "name a live pad with &pad=0..%d, or &clear=1\n",
                       DINPUT_PAD_MAX - 1);
    return;
  }
  outcome = control_command_assignment((unsigned)(player_number - 1), target,
                                       reason, sizeof reason);
  if (!delivered(fd, outcome, reason,
                 "the guest did not poll within 5s, so the assignment was "
                 "NOT applied\n")) {
    return;
  }
  control_reply_text(fd, 200, "OK", "player %d: %s\n", player_number, reason);
}

/*
 * WHERE THE OVERLAY'S CONTROLS ARE, AND WHAT THE STICK IS DOING.
 *
 * A caller that wants to press an on-screen control has to know where it is,
 * and computing that outside the process means keeping a second copy of the
 * layout -- which is exactly how a test stops testing the control the player
 * touches. The zones come from the same owner that draws them.
 *
 * The stick's deflection is here for the same reason: it is the only control
 * with a value rather than a state, and without it "the thumb is down" and
 * "the thumb is pushing" cannot be told apart from outside.
 *
 * The list is the overlay's last rendered frame, not the gate asked now: a
 * request landing in a long frame would otherwise find the HUD heartbeat
 * stale and report nothing while the screen shows every control.
 */
void control_route_controls(x2::native::Socket fd) {
  const x2::input::DrawnControls drawn = x2::input::touch_runtime_drawn();
  const x2::input::TouchVisual *visuals = drawn.visuals.data();
  const size_t count = drawn.visuals.size();
  x2::presentation::LayoutViewport viewport;
  char body[4096];
  size_t i;
  int at = 0;

  /* Four different things produce an empty overlay and they send a reader to
     four different places, so the empty answer names which one it is rather
     than leaving "(none)" to mean any of them. */
  /* A cinematic hides the gameplay controls and draws only its Skip button,
     from its own document; the empty answer would hide it. */
  x2::presentation::Rect skip;
  int skip_held = 0;
  if (!count && x2::input::touch_runtime_skip_button(&skip, &skip_held)) {
    control_reply_text(
        fd, 200, "OK", "skip button %g,%g %gx%g%s\n", (double)skip.left,
        (double)skip.top, (double)(skip.right - skip.left),
        (double)(skip.bottom - skip.top), skip_held ? " held" : "");
    return;
  }
  if (!count) {
    control_reply_text(fd, 200, "OK",
                       "the overlay drew no control in its last frame.\n"
                       "  touch play: %s\n"
                       "  gameplay controls: %s\n"
                       "  overlay: %s\n"
                       "Gameplay draws its controls, only in touch play; "
                       "a menu is the game's own and a cinematic draws only "
                       "its Skip button.\n",
                       x2::input::touch_runtime_active() ? "ACTIVE"
                                                         : "NOT active",
                       x2_gameplay_control_name(
                           x2_gameplay_control_state(gpu_frames_presented())),
                       x2::input::touch_runtime_overlay_visible()
                           ? "visible, but it published no zone"
                           : "NOT visible");
    return;
  }
  if (x2::input::touch_runtime_viewport(&viewport)) {
    at += snprintf(body + at, sizeof body - (size_t)at, "viewport %gx%g\n",
                   viewport.width, viewport.height);
  }
  for (i = 0; i < count && at < (int)sizeof body; i++) {
    const x2::input::TouchVisual *visual = &visuals[i];
    at += snprintf(
        body + at, sizeof body - (size_t)at, "%u %s %g,%g %gx%g %s", visual->id,
        visual->kind == x2::input::TouchVisualKind::Stick ? "stick" : "button",
        (double)visual->left, (double)visual->top,
        (double)(visual->right - visual->left),
        (double)(visual->bottom - visual->top),
        x2::input::touch_runtime_action_name(visual->action));
    if (visual->kind == x2::input::TouchVisualKind::Stick &&
        at < (int)sizeof body) {
      at += snprintf(body + at, sizeof body - (size_t)at, " deflect %.3f,%.3f",
                     (double)visual->deflect_x, (double)visual->deflect_y);
    }
    if (at < (int)sizeof body) {
      at += snprintf(body + at, sizeof body - (size_t)at, "\n");
    }
  }
  /* The game draws the use prompt button itself, so it is no visual. */
  if (at < (int)sizeof body && drawn.prompt) {
    const x2::presentation::Rect &prompt = drawn.prompt_rect;
    at += snprintf(body + at, sizeof body - (size_t)at,
                   "use-prompt %g,%g %gx%g%s\n", (double)prompt.left,
                   (double)prompt.top, (double)(prompt.right - prompt.left),
                   (double)(prompt.bottom - prompt.top),
                   drawn.prompt_held ? " held" : "");
  }
  /* The game's band of the lines kept out of that button: no control. */
  x2::presentation::Rect band;
  if (at < (int)sizeof body && x2::native::hud_message_band(&band)) {
    at += snprintf(body + at, sizeof body - (size_t)at,
                   "message-band %g,%g %gx%g\n", (double)band.left,
                   (double)band.top, (double)(band.right - band.left),
                   (double)(band.bottom - band.top));
  }
  /* The game's money notice while the mobile layout draws it. */
  x2::presentation::Rect money;
  if (at < (int)sizeof body && x2::native::hud_money_notice(&money)) {
    at += snprintf(body + at, sizeof body - (size_t)at, "money %g,%g %gx%g\n",
                   (double)money.left, (double)money.top,
                   (double)(money.right - money.left),
                   (double)(money.bottom - money.top));
  }
  /* The game's round minimap while the mobile layout has moved it. */
  x2::presentation::Rect map;
  if (at < (int)sizeof body && x2::native::hud_minimap_placed(&map)) {
    at += snprintf(body + at, sizeof body - (size_t)at, "minimap %g,%g %gx%g\n",
                   (double)map.left, (double)map.top,
                   (double)(map.right - map.left),
                   (double)(map.bottom - map.top));
  }
  control_reply_text(fd, 200, "OK", "%s", body);
}

} // namespace x2::native
