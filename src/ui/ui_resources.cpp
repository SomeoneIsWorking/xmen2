#include "ui_resources.h"

#include "../native/x2_log.h"
#include "ui_resources_data.h"

#include <cstdlib>

namespace x2::ui {

UiResource find_ui_resource(std::string_view name) {
  for (std::size_t i = 0; i < kUiResourceCount; i++) {
    if (name == kUiResources[i].name) {
      return {kUiResources[i].data, kUiResources[i].size};
    }
  }
  return {nullptr, 0};
}

UiResource ui_resource(std::string_view name) {
  const UiResource found = find_ui_resource(name);
  if (!found.data) {
    x2_log_error("UI resource %.*s is not built into this program; add it to "
                 "X2_UI_FILES in CMakeLists.txt.\n",
                 (int)name.size(), name.data());
    std::abort();
  }
  return found;
}

} // namespace x2::ui
