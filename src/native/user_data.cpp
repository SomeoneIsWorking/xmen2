#include "user_data.h"

#include "../config/config_directory.h"
#include "../config/environment.h"
#include "../input/input_record.h"
#include "../save/save_adoption.h"
#include "../save/save_directory.h"
#include "live_session.h"
#include "shell32.h"
#include "x2_log.h"

#include <filesystem>
#include <string>

#ifdef _WIN32
#include <windows.h>

#include <shlobj.h>
#endif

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

/* A folder with no save in it begins with a copy of the ones the player already
   has, in `own`, which `whose` names. */
void adopt_saves(const std::filesystem::path &own, const char *whose) {
  const std::filesystem::path folder = save_folder();
  if (own.empty() || folder.empty())
    return;
  std::string why;
  switch (x2::save::save_adopt(own, folder, &why)) {
  case x2::save::SaveAdoption::Kept:
    return;
  case x2::save::SaveAdoption::Adopted:
    x2_log_info("saves: this folder had none; copied %s into it\n", whose);
    return;
  case x2::save::SaveAdoption::Failed:
    x2_log_error("saves: %s were NOT copied: %s\n", whose, why.c_str());
    return;
  }
}

/* Where the 2005 game keeps its saves; nothing where it does not run. */
std::filesystem::path original_saves() {
#ifdef _WIN32
  wchar_t documents[MAX_PATH] = {};
  if (SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT,
                       documents) == S_OK)
    return std::filesystem::path(documents) / x2::save::kRetailSaveSubdirectory;
#endif
  return {};
}

} // namespace

int user_data_follow_launcher() {
  const char *data =
      x2::config::config_override_get(x2::config::ConfigOverride::LauncherData);
  if (!data || !data[0]) {
    adopt_saves(original_saves(), "the original game's");
    return 1;
  }
  const std::filesystem::path own = save_folder();
  if (x2::config::config_directory_use(data)) {
    adopt_saves(own, "the player's own");
    adopt_saves(original_saves(), "the original game's");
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

std::string user_data_folder() {
#if defined(__ANDROID__)
  const char *base = x2::config::config_directory();
#else
  const char *base = save_dir();
#endif
  return base != nullptr ? base : ".";
}

} // namespace x2::native
