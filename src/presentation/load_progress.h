#pragma once

#include <optional>

namespace x2::presentation {

/* How far a load is, measured in files opened: the game opens them one after
 * another, evenly through a load. How many a load will open is not known
 * beforehand, so the caller gives the usual number; near it the bar slows
 * down instead of filling early, and never goes back. Times are seconds of
 * any steady clock. */
class LoadProgress {
public:
  enum class Kind { Start, Level };

  /* A level's load inside the game's start is part of the start. */
  void begin(Kind kind, double now);
  void file_opened(double now);
  void end();

  bool running() const { return running_; }
  unsigned files() const { return files_; }
  double seconds(double now) const { return now - began_at_; }

  /* 0 to 1 once the load is long enough to be worth a bar; nothing before
     that, with no load running, or when the load stopped opening files. */
  std::optional<float> shown(double now) const;

private:
  bool running_ = false;
  Kind kind_ = Kind::Level;
  double began_at_ = 0.0;
  double last_file_at_ = 0.0;
  unsigned files_ = 0;
};

} // namespace x2::presentation
