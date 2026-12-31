#include "install_screen.hpp"

#if defined(__ANDROID__)
#include "../config/environment.h"
#include "install_device_android.hpp"
#include "install_look.hpp"
#include "install_steps.hpp"
#include "setup_ui/setup_ui.h"
#include "start_cover.h"
#include "x2_log.h"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace x2::native {

namespace {

using Step = InstallSteps::Step;

bool copies(Step step) {
  return step == Step::Copying || step == Step::Unpacking ||
         step == Step::Placing;
}

const char *copy_name(Step step) {
  switch (step) {
  case Step::Copying:
    return "Step 1 of 3: copying the ZIP.";
  case Step::Unpacking:
    return "Step 2 of 3: unpacking it.";
  default:
    return "Step 3 of 3: putting the game in its folder.";
  }
}

setup_ui::Config words(Step step) {
  setup_ui::Config config = install_look::words();
  config.copying_title = "Copying the game";
  if (copies(step))
    config.copying_message = std::string{copy_name(step)} +
                             " It goes on with the app in the background.";
  if (step == Step::Folder) {
    config.message = "Choose a folder on this device for X-Men Legends II. "
                     "The game and its saves are kept there.";
    config.hint = "For example Documents/X-Men Legends 2. It stays when the "
                  "app is removed; choose it again after a reinstall.";
    config.browse_label = "New folder";
    config.second_label = "Folder from before";
  } else {
    config.message = "Choose a ZIP of the installed PC game's folder. It is "
                     "unpacked into the chosen folder.";
    config.browse_label = "Choose the ZIP";
    config.second_label = "Another folder";
  }
  config.again_label = config.browse_label;
  return config;
}

/* Moves the steps on from a thread of its own: while the app is out of sight
 * SDL holds the one that draws. */
class StepsRunner {
public:
  StepsRunner(InstallSteps &steps, AndroidInstallDevice &device)
      : thread_([this, &steps, &device] {
          while (!stop_) {
            steps.advance();
            const InstallSteps::Shown shown = steps.shown();
            device.notify(copies(shown.step) ? copy_name(shown.step) : "",
                          shown.copied, shown.total);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
          }
          device.notify("", 0, 0);
        }) {}
  ~StepsRunner() {
    stop_ = true;
    thread_.join();
  }
  StepsRunner(const StepsRunner &) = delete;
  StepsRunner &operator=(const StepsRunner &) = delete;
  StepsRunner(StepsRunner &&) = delete;
  StepsRunner &operator=(StepsRunner &&) = delete;

private:
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

void take_requests(setup_ui::View &view, InstallSteps &steps) {
  if (view.take_second_request())
    steps.choose_second();
  for (const setup_ui::Request &request : view.poll()) {
    if (request.kind == setup_ui::RequestKind::Browse)
      steps.choose_first();
    else if (request.kind == setup_ui::RequestKind::Cancel)
      view.finish();
  }
}

void show(setup_ui::Session &session, const InstallSteps::Shown &shown) {
  session.reword(words(shown.step));
  if (shown.refusal.empty())
    session.reset();
  else
    install_look::refuse(session, shown.refusal, shown.refused_title);
}

/* Until there is a game to play, or the player leaves. */
void ask(InstallSteps &steps) {
  setup_ui::Session session(
      words(steps.shown().step), setup_ui::SessionOptions{},
      [](const std::vector<setup_ui::StagedFile> &) { return std::string{}; });
  setup_ui::View view(session, install_look::view_options());
  if (!view.open()) {
    x2_log_error("install setup: the setup screen could not open: %s\n",
                 view.last_error().c_str());
    return;
  }
  unsigned revision = 0;
  while (view.running()) {
    const InstallSteps::Shown shown = steps.shown();
    if (shown.step == Step::Done)
      break;
    if (shown.revision != revision)
      show(session, shown);
    revision = shown.revision;
    if (copies(shown.step))
      install_look::show_copy(session, shown.copied, shown.total);
    take_requests(view, steps);
    view.frame();
  }
  view.close();
}

} // namespace

std::string install_screen_ask() {
  AndroidInstallDevice device;
  InstallSteps steps(device);
  if (!steps.begin()) {
    const StepsRunner runner(steps, device);
    start_cover_lift();
    ask(steps);
    start_cover_show();
  }
  const InstallDevice::Found found = steps.shown().found;
  if (!found.directory.empty() && !found.saves.empty() &&
      config_override_set(x2::config::ConfigOverride::SaveDir,
                          found.saves.c_str(), 1) != 0) {
    x2_log_error("install setup: the saves folder could not be set.\n");
    return {};
  }
  return found.directory;
}

} // namespace x2::native
#endif
