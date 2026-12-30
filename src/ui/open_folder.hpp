#pragma once

#include <filesystem>

namespace x2::ui {

/* Shows `folder` in the system's file manager. */
void open_folder(const std::filesystem::path &folder);

} // namespace x2::ui
