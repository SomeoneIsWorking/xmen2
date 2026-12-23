#include "autosave_notice.hpp"

namespace x2::save {
namespace {

AutosaveNotice notice;

std::chrono::steady_clock::time_point from_now(double seconds) {
  return std::chrono::steady_clock::now() +
         std::chrono::duration_cast<std::chrono::steady_clock::duration>(
             std::chrono::duration<double>(seconds));
}

} // namespace

void AutosaveNotice::show(const char *text) {
  const std::lock_guard<std::mutex> lock(mutex_);
  saving_until_ = {};
  text_ = text;
  until_ = from_now(seconds_);
}

void AutosaveNotice::saving(bool coming) {
  const std::lock_guard<std::mutex> lock(mutex_);
  saving_until_ = coming ? from_now(saving_seconds_)
                         : std::chrono::steady_clock::time_point{};
}

void AutosaveNotice::saved() { show("Autosaved"); }

void AutosaveNotice::failed() { show("Autosave failed"); }

std::string AutosaveNotice::text() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  const auto now = std::chrono::steady_clock::now();
  if (now < saving_until_) {
    return "Saving...";
  }
  if (now >= until_) {
    return {};
  }
  return text_;
}

AutosaveNotice &autosave_notice() { return notice; }

} // namespace x2::save
