#pragma once

#include "setup_ui/setup_ui.h"

#include <cstdint>
#include <string>

/* What the first-run screen has in common on every platform: setup-ui in
 * X-Men's picture, emblem, colour and typeface. */
namespace x2::native::install_look {

/* The words that hold for every step. */
setup_ui::Config words();
setup_ui::ViewOptions view_options();

/* Shows `reason`, of which any line after the first is a detail behind the
 * screen's switch; without one the switch tells which XMen2.exe is needed. */
void refuse(setup_ui::Session &session, const std::string &reason,
            std::string title = {});

/* A copy of `total` bytes under way. */
void show_copy(setup_ui::Session &session, std::uint64_t copied,
               std::uint64_t total);

} // namespace x2::native::install_look
