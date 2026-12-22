#include "user_data.h"

#include "../config/config_directory.h"
#include "../config/environment.h"
#include "../input/input_record.h"
#include "live_session.h"
#include "x2_log.h"

#include <string>

namespace x2::native {

int user_data_follow_launcher() {
  const char *data =
      x2::config::config_override_get(x2::config::ConfigOverride::LauncherData);
  if (!data || !data[0] || x2::config::config_directory_use(data))
    return 1;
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
