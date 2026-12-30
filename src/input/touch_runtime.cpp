#include "touch_runtime.h"

#include "gameplay_control.h"

#include "../config/settings.h"
#include "../config/settings_store.h"
#include "../gpu/gpu_device.h"
#include "touch_census.h"
#include "touch_controls.h"
#include "touch_pad.h"
#include "touch_pad_publisher.h"
#include "touch_pointer.h"
#include "touch_skip_button.h"
#include "touch_source.h"
#include "touch_visuals.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace x2::input {
namespace {

lucent::touch::Phase phase_of(Uint32 event_type) {
  switch (event_type) {
  case SDL_EVENT_FINGER_DOWN:
    return lucent::touch::Phase::began;
  case SDL_EVENT_FINGER_MOTION:
    return lucent::touch::Phase::moved;
  case SDL_EVENT_FINGER_UP:
    return lucent::touch::Phase::ended;
  default:
    return lucent::touch::Phase::canceled;
  }
}

bool is_finger(Uint32 event_type) {
  return event_type == SDL_EVENT_FINGER_DOWN ||
         event_type == SDL_EVENT_FINGER_MOTION ||
         event_type == SDL_EVENT_FINGER_UP ||
         event_type == SDL_EVENT_FINGER_CANCELED;
}

bool is_release(lucent::touch::Phase phase) {
  return phase == lucent::touch::Phase::ended ||
         phase == lucent::touch::Phase::canceled;
}

} // namespace

/*
 * WHERE A CONTACT GOES, AND NOTHING ELSE.
 *
 * SDL contact acquisition on every platform -- a desktop touchscreen, a phone
 * and a browser reach this the same way -- and the one decision that follows:
 * a finger under a drawn control is a pad press, and any other finger outside
 * gameplay is the retail GUI's pointer. Gameplay draws TouchControls; every
 * other screen is the game's own, laid out for a finger by its menu's touch
 * owner. The pad belongs to PadPublisher, the retail pointer to
 * RetailPointer, and the account of what happened to the census. This composes
 * them and owns only the window, the live contacts, and the gate.
 */
class TouchRuntime {
public:
  void set_window(SDL_Window *window);
  bool viewport(x2::presentation::LayoutViewport &out) const;

  // True when the event was this owner's to handle.
  bool handle(const SDL_Event &event);
  void handle_lifecycle(const SDL_Event &event);
  void note_source(const SDL_Event &event);

  void cancel(TouchCancelCause cause);
  void set_hud_regions(const x2::presentation::HudRegions *regions);
  void set_hud_placement(const x2::presentation::HudPlacement *placement);
  void set_power_slots(const int icons[kPowerSlots]);
  bool take_pointer(TouchPointer &out);
  float take_pinch() { return pointer_.take_pinch(); }
  std::size_t visuals(TouchVisual *out, std::size_t capacity) const;
  // The skip button's rectangle and whether a finger is on it, while one is
  // drawn: touch play, a window, and a skip offered.
  bool skip_button(x2::presentation::Rect &rect, bool &held) const;
  bool use_prompt(x2::presentation::Rect &rect, bool &held) const;
  void note_drawn(std::span<const TouchVisual> visuals);
  DrawnControls drawn() const;
  bool clear_of_controls(x2::presentation::Rect natural,
                         x2::presentation::Rect &placed) const;

  bool has_window() const { return window_ != nullptr; }
  // The setting can force either end on every platform. ALWAYS is what makes
  // the layout reachable on a desktop with no touchscreen -- a layout nobody
  // can look at until it is on a phone is a layout that ships wrong.
  static bool active();
  bool overlay_visible() const;
  bool overlay_on_screen() const;
  // While touch play is the input, the virtual pad attached and player one's.
  void ready_pad();

private:
  struct Contact {
    float x = 0.0F;
    float y = 0.0F;
    bool active = false;
  };

  // A finger under a drawn control: zones, then the pad.
  bool route_to_controls(const SDL_Event &event);
  // A finger with no drawn control under it: the retail GUI's pointer.
  bool route_to_pointer(const SDL_Event &event);
  // A finger on the cinematic's skip button: the offered skip.
  bool route_to_skip(const SDL_TouchFingerEvent &finger);
  void publish(std::span<const ActionEvent> actions);
  void count_contact(Uint32 event_type) const;
  bool window_size(int &width, int &height) const;

  TouchControls controls_;
  PadPublisher pad_;
  PortraitPointer portraits_;
  RetailPointer pointer_;
  SkipButton skip_;
  std::map<SDL_FingerID, Contact> contacts_;
  std::set<std::uint32_t> active_zones_;
  SDL_Window *window_ = nullptr;
  /* The one viewport both the control zones and the relocated HUD lay out
     from, so neither owner computes its own and they cannot disagree about
     where the screen is. */
  x2::presentation::LayoutViewport viewport_{};
  // Written on the render thread, read by the control channel.
  mutable std::mutex drawn_lock_;
  DrawnControls drawn_;
};

namespace {
/* One owner, not a drawer of loose state. The C entry points below are a shim
   over this object and hold nothing of their own. */
TouchRuntime runtime;
} // namespace

bool TouchRuntime::active() {
  const unsigned mode = x2::config::settings_store()->touch_controls;
  return mode == x2::config::kTouchControlsAlways ||
         (mode == x2::config::kTouchControlsAuto &&
          x2::input::touch_source_is_touch());
}

bool TouchRuntime::overlay_visible() const {
  return window_ != nullptr && active() &&
         x2_gameplay_control_active(gpu_frames_presented());
}

bool TouchRuntime::overlay_on_screen() const {
  return window_ != nullptr && active() &&
         x2_gameplay_control_on_screen(gpu_frames_presented());
}

void TouchRuntime::ready_pad() {
  /* The game must be reading the pad before the first tap on a control: the
     press that claims it is lost while player one resolves. */
  if (window_ != nullptr && active()) {
    touch_pad::ensure();
    touch_pad::claim_player_one(x2::input::touch_source_is_touch() != 0);
  }
}

bool TouchRuntime::window_size(int &width, int &height) const {
  width = 0;
  height = 0;
  return SDL_GetWindowSizeInPixels(window_, &width, &height) && width > 0 &&
         height > 0;
}

void TouchRuntime::publish(std::span<const ActionEvent> actions) {
  if (actions.empty()) {
    return;
  }
  /* Selection belongs to the retail mouse handler, so a portrait tap leaves
     by the pointer and the rest by the pad. */
  for (const auto &event : portraits_.route(actions)) {
    pointer_.resolved(event.position, event.phase);
  }
  for (const auto &event : actions) {
    if (is_release(event.phase)) {
      active_zones_.erase(event.zone_id);
    } else {
      active_zones_.insert(event.zone_id);
    }
  }
  pad_.publish(actions);
}

void TouchRuntime::set_window(SDL_Window *window) {
  publish(controls_.cancel());
  contacts_.clear();
  publish(controls_.set_hud({}));
  window_ = window;
  if (!window_) {
    return;
  }
  touch_pad::prepare_for_host();
  int width = 0;
  int height = 0;
  if (!window_size(width, height)) {
    return;
  }
  SDL_Rect safe{0, 0, width, height};
  if (SDL_GetWindowSafeArea(window_, &safe)) {
    /* SDL answers in the window's points. */
    const float density = SDL_GetWindowPixelDensity(window_);
    if (density > 0.0F && density != 1.0F) {
      const auto pixels = [density](int at) {
        return static_cast<int>(static_cast<float>(at) * density + 0.5F);
      };
      safe = {pixels(safe.x), pixels(safe.y), std::min(pixels(safe.w), width),
              std::min(pixels(safe.h), height)};
    }
  } else {
    safe = {0, 0, width, height};
  }
  viewport_ = {static_cast<float>(width),
               static_cast<float>(height),
               static_cast<float>(safe.x),
               static_cast<float>(safe.y),
               static_cast<float>(width - safe.x - safe.w),
               static_cast<float>(height - safe.y - safe.h)};
  const Viewport layout{viewport_.width,
                        viewport_.height,
                        {viewport_.safe_left, viewport_.safe_top,
                         viewport_.safe_right, viewport_.safe_bottom}};
  publish(controls_.set_viewport(layout));
}

bool TouchRuntime::viewport(x2::presentation::LayoutViewport &out) const {
  if (!window_) {
    return false;
  }
  out = viewport_;
  return true;
}

void TouchRuntime::count_contact(Uint32 event_type) const {
  x2::input::TouchCensus &census = *x2::input::touch_census();
  switch (event_type) {
  case SDL_EVENT_FINGER_DOWN:
    census.contacts_down++;
    break;
  case SDL_EVENT_FINGER_MOTION:
    census.contacts_moved++;
    break;
  case SDL_EVENT_FINGER_UP:
    census.contacts_up++;
    break;
  default:
    census.contacts_canceled++;
    break;
  }
}

bool TouchRuntime::route_to_skip(const SDL_TouchFingerEvent &finger) {
  int width = 0;
  int height = 0;
  if (!window_size(width, height)) {
    return false;
  }
  return skip_.press(static_cast<std::int64_t>(finger.fingerID),
                     finger.x * static_cast<float>(width),
                     finger.y * static_cast<float>(height),
                     phase_of(finger.type), viewport_);
}

bool TouchRuntime::skip_button(x2::presentation::Rect &rect, bool &held) const {
  if (!window_ || !active() || !SkipButton::offered()) {
    return false;
  }
  rect = SkipButton::place(viewport_);
  held = skip_.held();
  return true;
}

bool TouchRuntime::route_to_pointer(const SDL_Event &event) {
  x2::input::TouchCensus &census = *x2::input::touch_census();
  int width = 0;
  int height = 0;
  if (!window_size(width, height)) {
    return true;
  }
  const SDL_TouchFingerEvent &finger = event.tfinger;
  const lucent::touch::Point at{finger.x * static_cast<float>(width),
                                finger.y * static_cast<float>(height)};
  if (!pointer_.contact(static_cast<std::int64_t>(finger.fingerID), at,
                        phase_of(event.type))) {
    census.pointer_refused++;
    return true;
  }
  census.pointer_events++;
  return true;
}

bool TouchRuntime::route_to_controls(const SDL_Event &event) {
  x2::input::TouchCensus &census = *x2::input::touch_census();
  int width = 0;
  int height = 0;
  if (!window_size(width, height)) {
    return true;
  }
  const SDL_TouchFingerEvent &finger = event.tfinger;
  const lucent::touch::Phase phase = phase_of(event.type);
  const bool held = contacts_.find(finger.fingerID) != contacts_.end();
  /* A release for a finger that never arrived (the control channel's
     phase=up does this) is not a contact. */
  if (!held && is_release(phase)) {
    return false;
  }
  Contact &contact = contacts_[finger.fingerID];
  contact.x = finger.x * static_cast<float>(width);
  contact.y = finger.y * static_cast<float>(height);
  contact.active = !is_release(phase);

  std::vector<lucent::touch::Contact> active;
  active.reserve(contacts_.size());
  for (const auto &[id, value] : contacts_) {
    if (value.active || id == finger.fingerID) {
      active.push_back(
          {static_cast<std::int64_t>(id),
           {value.x, value.y},
           id == finger.fingerID ? phase : lucent::touch::Phase::moved});
    }
  }
  const auto actions = controls_.route(active);
  census.zone_presses += actions.size();
  publish(actions);
  if (!contact.active) {
    contacts_.erase(finger.fingerID);
  }
  return true;
}

bool TouchRuntime::handle(const SDL_Event &event) {
  const bool finger = is_finger(event.type);
  /* Counted before the gates, because "no contact ever arrived" and "contacts
     arrived and went somewhere" are the two answers the report has to tell
     apart, and only this side of the gates can see the second one. */
  if (finger) {
    count_contact(event.type);
  }
  if (!window_) {
    if (finger) {
      x2::input::touch_census()->ignored_no_window++;
    }
    return false;
  }
  if (!overlay_visible()) {
    if (!contacts_.empty()) {
      cancel(TouchCancelCause::OverlayHidden);
    }
    if (!finger) {
      return false;
    }
    /* The skip button first: it sits ON the retail GUI, and a contact that
       reached the pointer as well would both skip and click whatever is
       drawn beneath it. */
    return route_to_skip(event.tfinger) || route_to_pointer(event);
  }
  /* Gameplay has begun under a held menu tap: retail's button must not be
     left down at a position nothing will press again. */
  if (pointer_.release_if_held()) {
    x2::input::touch_census()->pointer_events++;
  }
  if (!finger) {
    return false;
  }
  return route_to_controls(event);
}

void TouchRuntime::handle_lifecycle(const SDL_Event &event) {
  if (!window_) {
    return;
  }
  if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
      event.type == SDL_EVENT_WINDOW_HIDDEN ||
      event.type == SDL_EVENT_WINDOW_MINIMIZED) {
    cancel(TouchCancelCause::WindowGone);
  } else if (event.type == SDL_EVENT_WINDOW_RESIZED ||
             event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
             event.type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED) {
    set_window(window_);
  }
}

void TouchRuntime::note_source(const SDL_Event &event) {
  const bool was_touch = x2::input::touch_source_is_touch() != 0;
  x2::input::touch_source_note(&event);
  if (was_touch && !x2::input::touch_source_is_touch()) {
    /* Whatever was under a finger is not held any more: the zones that were
       down would otherwise stay down with the overlay gone. */
    cancel(TouchCancelCause::SourceChanged);
  }
}

void TouchRuntime::cancel(TouchCancelCause cause) {
  x2::input::TouchCensus &census = *x2::input::touch_census();
  switch (cause) {
  case TouchCancelCause::OverlayHidden:
    census.cancelled_overlay_hidden++;
    break;
  case TouchCancelCause::WindowGone:
    census.cancelled_window_gone++;
    break;
  case TouchCancelCause::SourceChanged:
    census.cancelled_source_changed++;
    break;
  case TouchCancelCause::WindowChanged:
    census.cancelled_window_changed++;
    break;
  }
  /* A lost window or a layout change lets go of the retail button too: the
     zones and the pointer are two routes out of one finger, and leaving
     either held is the same defect. The overlay merely being hidden is not
     one of them -- that is the state in which the pointer is IN USE. */
  if (cause != TouchCancelCause::OverlayHidden && pointer_.release_if_held()) {
    census.pointer_events++;
  }
  publish(controls_.cancel());
  publish(controls_.set_hud({}));
  publish(controls_.set_hud_placement(nullptr));
  contacts_.clear();
  active_zones_.clear();
  skip_.release();
}

void TouchRuntime::set_hud_placement(
    const x2::presentation::HudPlacement *placement) {
  publish(controls_.set_hud_placement(overlay_visible() ? placement : nullptr));
}

void TouchRuntime::set_hud_regions(
    const x2::presentation::HudRegions *regions) {
  if (!regions || !overlay_visible()) {
    publish(controls_.set_hud({}));
  } else {
    publish(controls_.set_hud(*regions));
  }
}

void TouchRuntime::set_power_slots(const int icons[kPowerSlots]) {
  std::array<int, kPowerSlots> next{};
  std::copy(icons, icons + kPowerSlots, next.begin());
  publish(controls_.set_power_icons(next));
}

bool TouchRuntime::take_pointer(TouchPointer &out) {
  if (!overlay_visible() && !contacts_.empty()) {
    cancel(TouchCancelCause::OverlayHidden);
  }
  return pointer_.take(out);
}

bool TouchRuntime::use_prompt(x2::presentation::Rect &rect, bool &held) const {
  const auto zone = controls_.use_prompt();
  if (!overlay_visible() || !zone) {
    return false;
  }
  rect = {zone->zone.left, zone->zone.top, zone->zone.right, zone->zone.bottom};
  held = active_zones_.contains(zone->zone.id);
  return true;
}

void TouchRuntime::note_drawn(std::span<const TouchVisual> visuals) {
  DrawnControls next;
  next.visuals.assign(visuals.begin(), visuals.end());
  // The prompt routes while the overlay draws; it is no visual of its own.
  if (!visuals.empty()) {
    next.prompt = use_prompt(next.prompt_rect, next.prompt_held);
  }
  const std::lock_guard<std::mutex> lock(drawn_lock_);
  drawn_ = std::move(next);
}

DrawnControls TouchRuntime::drawn() const {
  const std::lock_guard<std::mutex> lock(drawn_lock_);
  return drawn_;
}

bool TouchRuntime::clear_of_controls(x2::presentation::Rect natural,
                                     x2::presentation::Rect &placed) const {
  if (!overlay_visible()) {
    return false;
  }
  placed = controls_.clear_of_controls(natural);
  return true;
}

std::size_t TouchRuntime::visuals(TouchVisual *out,
                                  std::size_t capacity) const {
  const auto zones = overlay_visible()
                         ? controls_.zones()
                         : std::span<const TouchControls::ZoneVisual>{};
  return overlay_visuals(zones, active_zones_, controls_.stick_deflection(),
                         controls_.stick_ring(), out, capacity);
}

/* ------------------------------------------------------------------------ */
/* The C surface the host event pump, the HUD and the renderer call. It holds
   no state: every entry point below forwards to the one owner above. */

void touch_runtime_window(SDL_Window *new_window) {
  runtime.set_window(new_window);
}

int touch_runtime_viewport(x2::presentation::LayoutViewport *out) {
  return out && runtime.viewport(*out) ? 1 : 0;
}

int touch_runtime_event(const SDL_Event *event) {
  return event && runtime.handle(*event) ? 1 : 0;
}

void touch_runtime_lifecycle_event(const SDL_Event *event) {
  if (event) {
    runtime.handle_lifecycle(*event);
  }
}

void touch_runtime_note_source(const SDL_Event *event) {
  if (event) {
    runtime.note_source(*event);
  }
}

void touch_runtime_cancel(void) {
  runtime.cancel(TouchCancelCause::WindowChanged);
}

void touch_runtime_cancel_because(TouchCancelCause cause) {
  runtime.cancel(cause);
}

void touch_runtime_hud_regions(const x2::presentation::HudRegions *regions) {
  runtime.set_hud_regions(regions);
}

void touch_runtime_hud_placement(
    const x2::presentation::HudPlacement *placement) {
  runtime.set_hud_placement(placement);
}

void touch_runtime_power_slots(const int icons[kPowerSlots]) {
  runtime.set_power_slots(icons);
}

int touch_runtime_take_pointer(TouchPointer *pointer) {
  return pointer && runtime.take_pointer(*pointer) ? 1 : 0;
}

float touch_runtime_take_pinch(void) { return runtime.take_pinch(); }

size_t touch_runtime_visuals(TouchVisual *out, size_t capacity) {
  return runtime.visuals(out, capacity);
}

void touch_runtime_note_drawn(std::span<const TouchVisual> visuals) {
  runtime.note_drawn(visuals);
}

DrawnControls touch_runtime_drawn(void) { return runtime.drawn(); }

const char *touch_runtime_action_name(int action) {
  return touch_action_name(static_cast<TouchAction>(action));
}

int touch_runtime_skip_button(x2::presentation::Rect *rect, int *held) {
  x2::presentation::Rect placed{};
  bool pressed = false;
  if (!runtime.skip_button(placed, pressed)) {
    return 0;
  }
  if (rect) {
    *rect = placed;
  }
  if (held) {
    *held = pressed ? 1 : 0;
  }
  return 1;
}

int touch_runtime_use_prompt(x2::presentation::Rect *rect, int *held) {
  x2::presentation::Rect placed{};
  bool pressed = false;
  if (!runtime.use_prompt(placed, pressed)) {
    return 0;
  }
  if (rect) {
    *rect = placed;
  }
  if (held) {
    *held = pressed ? 1 : 0;
  }
  return 1;
}

int touch_runtime_clear_of_controls(x2::presentation::Rect natural,
                                    x2::presentation::Rect *placed) {
  return placed && runtime.clear_of_controls(natural, *placed) ? 1 : 0;
}

int touch_runtime_active(void) { return TouchRuntime::active() ? 1 : 0; }

int touch_runtime_overlay_visible(void) {
  return runtime.overlay_visible() ? 1 : 0;
}

int touch_runtime_overlay_on_screen(void) {
  return runtime.overlay_on_screen() ? 1 : 0;
}

void touch_runtime_ready_pad(void) { runtime.ready_pad(); }

void touch_runtime_report(const char *tag) {
  touch_census_report(tag, runtime.has_window() ? 1 : 0,
                      touch_pad::host_devices(), touch_pad::host_capable());
}

} // namespace x2::input
