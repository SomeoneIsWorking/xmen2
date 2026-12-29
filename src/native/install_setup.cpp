/* Which PC installation this start plays: the one given, the remembered one,
 * or the one the player chooses on the first-run screen (install_screen). */
#include "install_setup.h"

#include "../config/environment.h"
#include "install_picker.h"
#include "install_screen.hpp"
#include "x2_log.h"

#include <cerrno>
#include <cstring>
#include <string>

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

#if defined(__EMSCRIPTEN__)

bool ask(std::string &directory) {
  (void)directory;
  x2_log_error("install setup: the browser chooses its install on the page.\n");
  return false;
}

#else

bool ask(std::string &directory) {
  directory = install_screen_ask();
  return !directory.empty();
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
  } else if (!kInstallScreenRemembers &&
             install_picker_saved_directory(saved, sizeof saved)) {
    directory = saved;
  } else if (hidden) {
    x2_log_error("x2native: no PC installation is chosen, and a --no-window "
                 "run does not open the setup screen to ask for one. Start it "
                 "once with its window, or give the folder that holds "
                 "XMen2.exe.\n");
    return kInstallRefused;
  } else if (ask(directory)) {
    if (!kInstallScreenRemembers)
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
