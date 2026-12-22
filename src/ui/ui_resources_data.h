#pragma once

#include <cstddef>

namespace x2::ui {

/* The table tools/embed_ui_resources.py writes; ui_resources.cpp reads it. */
struct UiResourceRow {
  const char *name;
  const char *data;
  std::size_t size;
};
extern const UiResourceRow kUiResources[];
extern const std::size_t kUiResourceCount;

} // namespace x2::ui
