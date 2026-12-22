#pragma once

#include <cstddef>
#include <string_view>

namespace x2::ui {

/* One of the port's own UI files: a typeface, a stylesheet, an icon. They are
   part of the program (CMakeLists.txt's X2_UI_FILES), so none can be missing,
   unreadable or from another version while it runs. */
struct UiResource {
  const char *data;
  std::size_t size;
};

/* The file called `name`; naming one that was not built in is fatal. */
UiResource ui_resource(std::string_view name);
/* The same, or no data. */
UiResource find_ui_resource(std::string_view name);

} // namespace x2::ui
