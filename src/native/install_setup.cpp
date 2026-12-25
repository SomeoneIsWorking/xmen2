/* The first-run choice of the player's PC installation. On desktop it is the
 * shared setup-ui screen in its own SDL window: Browse opens the system's file
 * window, and install_picker judges the executable, folder or ZIP chosen. */
#include "install_setup.h"

#include "../config/environment.h"
#include "android_bridge.h"
#include "install_picker.h"
#include "install_requirements.h"
#include "x2_log.h"

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
#include "../config/config_directory.h"
#include "../ui/ui_resources.h"
#include "../ui/window_icon.hpp"
#include "setup_ui/setup_ui.h"
#include "setup_ui/system_dialog.h"
#endif

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace x2::native {

namespace {

constexpr unsigned kPathCapacity = 4096;

/* Accept `selection` as the installation; fills `directory` or names why not.
 */
std::string judge(const std::string &selection, std::string &directory) {
  char resolved[kPathCapacity];
  char reason[512];
  if (!install_picker_resolve_selection(selection.c_str(), nullptr, resolved,
                                        sizeof resolved, reason,
                                        sizeof reason)) {
    return reason[0] ? reason
                     : "That is not a usable X-Men Legends II install.";
  }
  directory = resolved;
  return {};
}

#if defined(__ANDROID__)

bool ask(std::string &directory) {
  const char *source = android_install_source();
  if (!source) {
    x2_log_error(
        "install setup: Android setup has not supplied an install source.\n");
    return false;
  }
  const std::string why = judge(source, directory);
  if (!why.empty()) {
    x2_log_error("install setup: Android install source rejected: %s\n",
                 why.c_str());
    return false;
  }
  return true;
}

#elif defined(__EMSCRIPTEN__)

bool ask(std::string &directory) {
  (void)directory;
  x2_log_error("install setup: the browser chooses its install on the page.\n");
  return false;
}

#else

setup_ui::Config screen_config() {
  setup_ui::Config config;
  config.title = "X-Men Legends II";
  config.message = "Choose your PC installation of X-Men Legends II.";
  config.hint = "XMen2.exe, the folder that holds it, or a ZIP containing "
                "exactly one XMen2.exe." X2_ACCEPTED_GAME_FILES;
  config.footer = "Unofficial native port. No game files are included; use "
                  "your own legally obtained copy.";
  config.files = {{"install", "", "PC installation"}};
  config.placement = setup_ui::Placement::Adopt;
  config.browse_label = "Choose installation";
  config.accepted_message = "Installation accepted.";
  return config;
}

/* The setup screen takes its font as a file and reads it whole when it opens,
 * so the built-in one is on disk only between these two. */
class SetupFont {
public:
  SetupFont() {
    if (x2::config::config_directory_ensure() != 0) {
      return;
    }
    path_ = std::filesystem::path{x2::config::config_directory()} /
            "setup-font.ttf";
    const x2::ui::UiResource font =
        x2::ui::ui_resource("LatoLatin-Regular.ttf");
    std::ofstream file{path_, std::ios::binary};
    file.write(reinterpret_cast<const char *>(font.data),
               static_cast<std::streamsize>(font.size));
  }
  ~SetupFont() {
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }
  SetupFont(const SetupFont &) = delete;
  SetupFont &operator=(const SetupFont &) = delete;
  SetupFont(SetupFont &&) = delete;
  SetupFont &operator=(SetupFont &&) = delete;

  std::string path() const { return path_.string(); }

private:
  std::filesystem::path path_;
};

constexpr const char *kNoFileWindow =
    "This system could not open a window for choosing files. Drag XMen2.exe, "
    "its folder or a ZIP onto this window instead.";

setup_ui::DialogRequest file_window() {
  setup_ui::DialogRequest request;
  request.filters = {{"XMen2.exe or a ZIP of the game", "exe;zip"},
                     {"All files", "*"}};
  return request;
}

bool ask(std::string &directory) {
  /* The session shows only what its validator says, so a file window that did
   * not open is reported as a refused selection. */
  std::string refusal;
  setup_ui::Session session(
      screen_config(), setup_ui::SessionOptions{},
      [&](const std::vector<setup_ui::StagedFile> &files) {
        directory.clear();
        if (!refusal.empty()) {
          return std::exchange(refusal, {});
        }
        if (files.size() != 1) {
          return std::string{"Choose one XMen2.exe, folder or ZIP."};
        }
        return judge(files.front().path.string(), directory);
      });
  const x2::ui::WindowIcon icon;
  setup_ui::ViewOptions options;
  options.icon = icon.surface();
  options.window_title = "X-Men Legends II setup";
  const SetupFont font;
  options.font_path = font.path();
  setup_ui::View view(session, options);
  if (!view.open()) {
    x2_log_error("install setup: the setup screen could not open: %s\n",
                 view.last_error().c_str());
    return false;
  }
  std::optional<setup_ui::SystemDialog> dialog;
  const auto select = [&session](const std::filesystem::path &path) {
    std::string error;
    session.reset();
    session.add_selected({path}, error);
  };
  while (view.running()) {
    for (const setup_ui::Request &request : view.poll()) {
      if (request.kind == setup_ui::RequestKind::Browse) {
        if (!dialog) {
          dialog.emplace(file_window());
        }
      } else if (request.kind == setup_ui::RequestKind::Cancel) {
        view.finish();
      }
    }
    if (dialog) {
      using State = setup_ui::SystemDialog::State;
      const setup_ui::SystemDialog::Answer answer = dialog->answer();
      if (answer.state != State::Open) {
        dialog.reset();
      }
      if (answer.state == State::Chosen) {
        select(answer.paths.front());
      } else if (answer.state == State::Failed) {
        x2_log_error("install setup: the file window failed: %s\n",
                     answer.error.c_str());
        refusal = kNoFileWindow;
        select(".");
      }
    }
    session.validate_if_ready();
    if (session.status() == setup_ui::Status::Accepted) {
      /* One more frame, so the player sees the install accepted. */
      view.frame();
      view.close();
      return true;
    }
    view.frame();
  }
  view.close();
  return false;
}

#endif

} // namespace

int install_setup_resolve_env(int appimage_product, const char *install_dir,
                              bool hidden) {
  const char *current =
      config_override_get(x2::config::ConfigOverride::GamePcDir);
  const bool given = install_dir && install_dir[0];
  if (!appimage_product || (!given && current && current[0]))
    return 0;
  char saved[kPathCapacity];
  std::string directory;
  if (given) {
    const std::string executable = std::string{install_dir} + "/XMen2.exe";
    const std::string why = judge(executable, directory);
    if (!why.empty()) {
      x2_log_error("x2native: \"%s\" cannot be played: %s\n", install_dir,
                   why.c_str());
      return kInstallRefused;
    }
  } else if (install_picker_saved_directory(saved, sizeof saved)) {
    directory = saved;
  } else if (hidden) {
    x2_log_error("x2native: no PC installation is chosen, and a --no-window "
                 "run does not open the setup screen to ask for one. Start it "
                 "once with its window, or give the folder that holds "
                 "XMen2.exe.\n");
    return kInstallRefused;
  } else if (ask(directory)) {
    install_picker_remember_directory(directory.c_str());
  } else {
    x2_log_error("x2native: no PC installation was selected; exiting.\n");
    return 1;
  }
  if (config_override_set(x2::config::ConfigOverride::GamePcDir,
                          directory.c_str(), 1) != 0) {
    x2_log_error("x2native: could not set the selected installation: %s\n",
                 strerror(errno));
    return 2;
  }
  return 0;
}

} // namespace x2::native
