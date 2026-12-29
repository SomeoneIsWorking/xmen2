#include "install_screen.hpp"

#include "../ui/window_icon.hpp"
#include "install_judging.hpp"
#include "install_look.hpp"
#include "setup_ui/setup_ui.h"
#include "x2_log.h"

#include <optional>
#include <utility>
#include <vector>

namespace x2::native {

namespace {

setup_ui::Config words() {
  setup_ui::Config config = install_look::words();
  config.message = "Choose your PC installation of X-Men Legends II.";
  config.hint = "XMen2.exe, the folder that holds it, or a ZIP of that folder.";
  config.browse_label = "Choose XMen2.exe or a ZIP";
  config.again_label = "Choose another file";
  config.second_label = "Choose the folder";
  config.copying_title = "Unpacking your game";
  config.copying_message = "This is done once.";
  return config;
}

setup_ui::ViewOptions view_options(const x2::ui::WindowIcon &icon) {
  setup_ui::ViewOptions options = install_look::view_options();
  options.icon = icon.surface();
  return options;
}

class InstallScreen {
public:
  InstallScreen();
  std::string ask();

private:
  /* What setup-ui was given, by a window or a drop. It is judged on its own
   * thread, so the answer to setup-ui is only ever the finished verdict. */
  std::string received(const std::vector<setup_ui::StagedFile> &files);
  void take_requests();
  void judge();

  x2::ui::WindowIcon icon_;
  setup_ui::Session session_;
  setup_ui::View view_;
  std::optional<std::string> to_judge_;
  std::string directory_;
  InstallJudging judging_;
};

InstallScreen::InstallScreen()
    : session_(words(), setup_ui::SessionOptions{},
               [this](const std::vector<setup_ui::StagedFile> &files) {
                 return received(files);
               }),
      view_(session_, view_options(icon_)) {}

std::string
InstallScreen::received(const std::vector<setup_ui::StagedFile> &files) {
  if (files.size() == 1 && files.front().path.string() == directory_)
    return {};
  if (files.size() == 1)
    to_judge_ = files.front().path.string();
  return "Choose one XMen2.exe, folder or ZIP.";
}

void InstallScreen::take_requests() {
  setup_ui::DialogRequest window;
  bool wanted = view_.take_second_request();
  if (wanted)
    window.kind = setup_ui::DialogRequest::Kind::Folder;
  for (const setup_ui::Request &request : view_.poll()) {
    if (request.kind == setup_ui::RequestKind::Browse) {
      wanted = true;
      window.kind = setup_ui::DialogRequest::Kind::File;
      window.filters = {{"XMen2.exe or a ZIP of the game", "exe;zip"},
                        {"All files", "*"}};
    } else if (request.kind == setup_ui::RequestKind::Cancel) {
      view_.finish();
    }
  }
  if (wanted && !judging_.running())
    view_.choose(std::move(window), "Your installation of X-Men Legends II");
}

void InstallScreen::judge() {
  if (auto chosen = std::exchange(to_judge_, std::nullopt);
      chosen && !judging_.running()) {
    session_.reset();
    judging_.start(std::move(*chosen));
  }
  if (judging_.running() && judging_.total())
    install_look::show_copy(session_, judging_.written(), judging_.total());
  const std::optional<InstallJudging::Verdict> verdict =
      judging_.take_verdict();
  if (!verdict)
    return;
  if (verdict->directory.empty()) {
    install_look::refuse(session_, verdict->refusal);
    return;
  }
  directory_ = verdict->directory;
  std::string error;
  session_.reset();
  session_.add_selected({directory_}, error);
  session_.validate_if_ready();
}

std::string InstallScreen::ask() {
  if (!view_.open()) {
    x2_log_error("install setup: the setup screen could not open: %s\n",
                 view_.last_error().c_str());
    return {};
  }
  while (view_.running()) {
    take_requests();
    if (const auto chosen = view_.take_choice(); chosen && !chosen->empty()) {
      std::string error;
      session_.reset();
      session_.add_selected(*chosen, error);
    }
    session_.validate_if_ready();
    judge();
    view_.frame();
    /* That frame has shown the player that it was accepted. */
    if (session_.status() == setup_ui::Status::Accepted) {
      view_.close();
      return directory_;
    }
  }
  view_.close();
  return {};
}

} // namespace

std::string install_screen_ask() { return InstallScreen{}.ask(); }

} // namespace x2::native
