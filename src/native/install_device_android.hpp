#pragma once

#if defined(__ANDROID__)
#include "install_steps.hpp"

#include <jni.h>

#include <string>

namespace x2::native {

/* The device behind Android's setup: XMen2InstallSetup.java, reached through
 * the activity. */
class AndroidInstallDevice final : public InstallDevice {
public:
  AndroidInstallDevice();
  ~AndroidInstallDevice() override;

  Found find() override;
  void pick_folder() override;
  void pick_archive() override;
  void place_game(const std::string &directory) override;
  void discard_copies() override;
  std::optional<Happened> next_event() override;
  Copy copy() override;

  /* The words of the notification while copies run; empty takes it away. */
  void notify(const std::string &text, std::uint64_t copied,
              std::uint64_t total);

private:
  void call(const char *method) const;

  jobject setup_ = nullptr;
};

} // namespace x2::native
#endif
