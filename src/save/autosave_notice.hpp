#ifndef X2_AUTOSAVE_NOTICE_HPP
#define X2_AUTOSAVE_NOTICE_HPP

/* The on-screen word around an autosave: that one is coming, then how it went.
 * The guest poll sets it and the UI pass reads it. */

#include <chrono>
#include <mutex>
#include <string>

namespace x2::save {

class AutosaveNotice {
public:
  explicit AutosaveNotice(double seconds = 3.0, double saving_seconds = 0.5)
      : seconds_(seconds), saving_seconds_(saving_seconds) {}

  /* Whether a save is on its way, said again on every poll that finds it so.
     Shown until saved() or failed() replaces it or the save is called off, and
     dropped when the polls stop, as they do under some cutscenes. */
  void saving(bool coming);
  void saved();
  void failed();
  /* The word to draw now, or empty. */
  std::string text() const;

private:
  void show(const char *text);

  double seconds_, saving_seconds_;
  mutable std::mutex mutex_;
  std::string text_;
  std::chrono::steady_clock::time_point until_{}, saving_until_{};
};

/* The process's one notice. */
AutosaveNotice &autosave_notice();

} // namespace x2::save

#endif
