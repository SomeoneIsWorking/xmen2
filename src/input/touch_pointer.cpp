#include "touch_pointer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace x2::input {
namespace {

/* Closer than this two fingers are one spot, and a share of their distance
   means nothing. */
constexpr float kNearestFingers = 24.0F;

/* What a phase does to the one button: press, release, or move the cursor
   without touching it. */
int button_change_for(lucent::touch::Phase phase) {
  switch (phase) {
  case lucent::touch::Phase::began:
    return 1;
  case lucent::touch::Phase::ended:
  case lucent::touch::Phase::canceled:
    return 0;
  default:
    return -1;
  }
}

} // namespace

void RetailPointer::queue(lucent::touch::Point at, int button_change) {
  pending_.push_back(
      {1, at.x, at.y, button_change, static_cast<uint32_t>(SDL_GetTicks()), 0});
}

bool RetailPointer::contact(std::int64_t contact_id, lucent::touch::Point at,
                            lucent::touch::Phase phase) {
  const bool lifted = button_change_for(phase) == 0;
  if (!owner_.accepts(contact_id, phase)) {
    if (!second_ && phase == lucent::touch::Phase::began) {
      second_ = SecondFinger{contact_id, at};
      pinch_from_ = spread();
    } else if (second_ && second_->id == contact_id) {
      second_->at = at;
      if (lifted) {
        second_.reset();
      }
    }
    return false;
  }
  if (lifted) {
    second_.reset();
  }
  at_ = at;
  queue(at, button_change_for(phase));
  return true;
}

float RetailPointer::spread() const {
  return std::max(kNearestFingers,
                  std::hypot(second_->at.x - at_.x, second_->at.y - at_.y));
}

float RetailPointer::take_pinch() {
  if (!second_) {
    return 1.0F;
  }
  const float now = spread();
  return now / std::exchange(pinch_from_, now);
}

void RetailPointer::resolved(lucent::touch::Point at,
                             lucent::touch::Phase phase) {
  queue(at, button_change_for(phase));
}

void RetailPointer::click_client(int client_x, int client_y) {
  const auto now = static_cast<uint32_t>(SDL_GetTicks());
  const auto x = static_cast<float>(client_x);
  const auto y = static_cast<float>(client_y);
  pending_.push_back({1, x, y, -1, now, 1});
  pending_.push_back({1, x, y, 1, now, 1});
  pending_.push_back({1, x, y, 0, now, 1});
}

bool RetailPointer::release_if_held() {
  if (!owner_.held()) {
    return false;
  }
  owner_.release();
  second_.reset();
  queue(at_, 0);
  return true;
}

bool RetailPointer::take(TouchPointer &out) {
  if (pending_.empty()) {
    return false;
  }
  out = pending_.front();
  pending_.pop_front();
  return true;
}

} // namespace x2::input
