#include "binding_capture.hpp"

#include <SDL3/SDL.h>

#include <mutex>
#include <string>

#include "binding_rows.h"
#include "dinput_system.h"
#include "pad_binding_rows.hpp"
#include "pad_event_code.hpp"
#include "player_seats.hpp"
#include "settings_store.h"
#include "x2_log.h"

namespace x2::input {
namespace {

class BindingCapture {
public:
  void begin(CaptureTarget target) {
    const std::lock_guard<std::mutex> hold(lock_);
    target_ = target;
    releasing_ = Release::None;
    deadline_ = SDL_GetTicks() + kPadWaitSeconds * 1000u;
  }

  std::optional<CaptureTarget> target() {
    const std::lock_guard<std::mutex> hold(lock_);
    expire();
    return target_;
  }

  unsigned seconds_left() {
    const std::lock_guard<std::mutex> hold(lock_);
    const std::uint64_t now = SDL_GetTicks();
    return now >= deadline_
               ? 1u
               : static_cast<unsigned>((deadline_ - now + 999u) / 1000u);
  }

  bool active() {
    const std::lock_guard<std::mutex> hold(lock_);
    expire();
    return target_.has_value() || releasing_ != Release::None;
  }

  bool event(const SDL_Event &event) {
    const std::lock_guard<std::mutex> hold(lock_);
    expire();
    if (releasing_ != Release::None) {
      if (released(event)) {
        releasing_ = Release::None;
      }
      return input(event);
    }
    if (!target_) {
      return false;
    }
    if (target_->device != CaptureDevice::Keyboard) {
      const auto pressed = pad_event_code(event);
      if (pressed && target_->device == CaptureDevice::Seat) {
        seat(event, *pressed);
        return true;
      }
      if (pressed) {
        button(*pressed);
        return true;
      }
      if (event.type == SDL_EVENT_KEY_DOWN && event.key.repeat == 0) {
        cancel(Release::Key, static_cast<unsigned>(event.key.scancode));
        return true;
      }
      if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        return true; /* A button the game has no code for. */
      }
    }
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.repeat == 0) {
      key(event);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      cancel(Release::Mouse, event.button.button);
    } else if (event.type == SDL_EVENT_FINGER_DOWN) {
      cancel(Release::Finger, 0u);
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
      cancel(Release::Pad, event.gbutton.button);
    }
    return input(event);
  }

private:
  enum class Release { None, Key, Mouse, Finger, Pad, PadCode };

  /* A controller wait nobody answered. */
  void expire() {
    if (target_ && target_->device != CaptureDevice::Keyboard &&
        SDL_GetTicks() >= deadline_) {
      target_.reset();
      x2_log_info("BINDING CAPTURE: no button in %u seconds; nothing was "
                  "changed.\n",
                  kPadWaitSeconds);
    }
  }

  static bool input(const SDL_Event &event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      return true;
    default:
      return false;
    }
  }

  bool released(const SDL_Event &event) const {
    switch (releasing_) {
    case Release::Key:
      return event.type == SDL_EVENT_KEY_UP && event.key.scancode == code_;
    case Release::Mouse:
      return event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
             event.button.button == code_;
    case Release::Finger:
      return event.type == SDL_EVENT_FINGER_UP;
    case Release::Pad:
      return event.type == SDL_EVENT_GAMEPAD_BUTTON_UP &&
             event.gbutton.button == code_;
    case Release::PadCode:
      return pad_event_released(event, code_);
    case Release::None:
      return true;
    }
    return true;
  }

  void key(const SDL_Event &event) {
    const CaptureTarget target = *target_;
    target_.reset();
    releasing_ = Release::Key;
    code_ = static_cast<unsigned>(event.key.scancode);
    if (event.key.key == SDLK_ESCAPE) {
      x2_log_info("BINDING CAPTURE: cancelled by Escape.\n");
      return;
    }
    const unsigned dik = event.key.key == SDLK_DELETE
                             ? 0u
                             : dinput_system_dik(event.key.scancode);
    if (event.key.key != SDLK_DELETE && dik == 0u) {
      x2_log_info("BINDING CAPTURE: scancode %u has no DirectInput key; "
                  "the binding is unchanged.\n",
                  code_);
      return;
    }
    x2::config::Settings *settings = x2::config::settings_store();
    x2::config::KeyboardProfile &profile =
        settings->keyboard_profile[target.profile];
    const x2::config::KeyboardProfile before = profile;
    profile.keyboard[target.row] = static_cast<std::uint16_t>(dik);
    profile.keyboard_set[target.row] = 1u;
    char why[256] = "";
    if (!x2::config::settings_store_save(why, static_cast<int>(sizeof why))) {
      profile = before;
      x2_log_error("BINDING CAPTURE: keyboard %u row %u was not saved: %s.\n",
                   target.profile + 1u, target.row, why);
      return;
    }
    x2_log_info("BINDING CAPTURE: keyboard %u row %u is now DIK 0x%02x.\n",
                target.profile + 1u, target.row, dik);
  }

  void button(std::uint32_t code) {
    const CaptureTarget target = *target_;
    x2::config::Settings *settings = x2::config::settings_store();
    x2::config::PadProfile &profile = settings->pad_profile[target.profile];
    const x2::config::PadProfile before = profile;
    if (!pad_binding_assign(profile, target.row, code)) {
      return; /* Not a button this action can have: still waiting. */
    }
    target_.reset();
    releasing_ = Release::PadCode;
    code_ = code;
    char why[256] = "";
    if (!x2::config::settings_store_save(why, static_cast<int>(sizeof why))) {
      profile = before;
      x2_log_error("BINDING CAPTURE: player %u's controller row %u was not "
                   "saved: %s.\n",
                   target.profile + 1u, target.row, why);
      return;
    }
    x2_log_info("BINDING CAPTURE: player %u's controller row %u is now pad "
                "code 0x%02x.\n",
                target.profile + 1u, target.row, code);
  }

  void seat(const SDL_Event &event, std::uint32_t code) {
    /* An event of either kind names its joystick. */
    const std::uint32_t joystick = event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION
                                       ? event.gaxis.which
                                       : event.gbutton.which;
    const unsigned player = target_->profile;
    std::string why;
    if (!player_seats().take_pad(*x2::config::settings_store(), player,
                                 joystick, &why)) {
      x2_log_info("BINDING CAPTURE: player %u did not take the controller: "
                  "%s.\n",
                  player + 1u, why.c_str());
      return;
    }
    target_.reset();
    releasing_ = Release::PadCode;
    code_ = code;
    x2_log_info("BINDING CAPTURE: player %u holds the controller it pressed.\n",
                player + 1u);
  }

  void cancel(Release release, unsigned code) {
    target_.reset();
    releasing_ = release;
    code_ = code;
    x2_log_info("BINDING CAPTURE: cancelled.\n");
  }

  std::mutex lock_;
  std::optional<CaptureTarget> target_;
  Release releasing_ = Release::None;
  unsigned code_ = 0u;
  std::uint64_t deadline_ = 0u;
};

BindingCapture g_capture;

} // namespace

void binding_capture_begin(CaptureTarget target) { g_capture.begin(target); }

std::optional<CaptureTarget> binding_capture_target() {
  return g_capture.target();
}

unsigned binding_capture_seconds_left() { return g_capture.seconds_left(); }

bool binding_capture_active() { return g_capture.active(); }

bool binding_capture_event(const SDL_Event &event) {
  return g_capture.event(event);
}

} // namespace x2::input
