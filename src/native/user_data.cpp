#include "user_data.h"

#include "../config/config_directory.h"
#include "../config/environment.h"
#include "../input/input_record.h"
#include "../save/save_adoption.h"
#include "../save/save_directory.h"
#include "live_session.h"
#include "x2_log.h"

#include <filesystem>
#include <string>

namespace x2::native {

namespace {

std::filesystem::path save_folder() {
  const char *root = x2::config::config_directory();
  if (!root)
    return {};
  const std::string text = root;
  return std::filesystem::path(std::u8string(text.begin(), text.end())) /
         x2::save::kRetailSaveSubdirectory;
}

/* The launcher's folder has its own saves; the first start there begins with
   the ones the player already has. */
void adopt_saves(const std::filesystem::path &own) {
  const std::filesystem::path folder = save_folder();
  if (own.empty() || folder.empty())
    return;
  std::string why;
  switch (x2::save::save_adopt(own, folder, &why)) {
  case x2::save::SaveAdoption::Kept:
    return;
  case x2::save::SaveAdoption::Adopted:
    x2_log_info("saves: the launcher's folder had none; copied the player's "
                "own into it\n");
    return;
  case x2::save::SaveAdoption::Failed:
    x2_log_error("saves: the player's own were NOT copied to the launcher's "
                 "folder: %s\n",
                 why.c_str());
    return;
  }
}

} // namespace

int user_data_follow_launcher() {
  const char *data =
      x2::config::config_override_get(x2::config::ConfigOverride::LauncherData);
  if (!data || !data[0])
    return 1;
  const std::filesystem::path own = save_folder();
  if (x2::config::config_directory_use(data)) {
    adopt_saves(own);
    return 1;
  }
  x2_log_error("x2native: RECOMPLAUNCHER_DATA is not an absolute folder: "
               "\"%s\"\n",
               data);
  return 0;
}

void user_data_place_artifacts() {
  if (!x2::config::config_directory_ensure())
    return;
  const std::string base = x2::config::config_directory();
  x2::input::input_record_set_directory((base + "/recordings").c_str());
  live_session_set_directory((base + "/run").c_str());
}

} // namespace x2::native
