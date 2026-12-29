#include "install_look.hpp"

#include "../ui/ui_resources.h"
#include "install_requirements.h"
#include "x2_log.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

namespace x2::native::install_look {

namespace {

constexpr const char *kPicture = "setup_scene.png";
constexpr const char *kEmblem = "setup_emblem.png";
constexpr const char *kFont = "LatoLatin-Regular.ttf";
constexpr const char *kBoldFont = "LatoLatin-Bold.ttf";

std::string amount(std::uint64_t bytes) {
  std::array<char, 32> text{};
  std::snprintf(text.data(), text.size(), "%.2f GB",
                static_cast<double>(bytes) / 1e9);
  return text.data();
}

} // namespace

setup_ui::Config words() {
  setup_ui::Config config;
  config.title = "Add your game";
  config.footer = "Unofficial native port. No game files are included; use "
                  "your own legally obtained copy.";
  config.files = {{"install", "", "PC installation"}};
  config.placement = setup_ui::Placement::Adopt;
  config.refused_title = "This one won't work";
  config.accepted_title = "Ready to play";
  config.accepted_message = "Starting the game.";
  return config;
}

setup_ui::ViewOptions view_options() {
  setup_ui::ViewOptions options;
  options.window_title = "X-Men Legends II setup";
  for (const char *name : {kPicture, kEmblem, kFont, kBoldFont}) {
    const x2::ui::UiResource file = x2::ui::ui_resource(name);
    options.design.files.push_back({name, std::string{file.data, file.size}});
  }
  options.design.picture = kPicture;
  options.design.picture_align = "27% 100%"; /* The pyramid stays in sight. */
  options.design.emblem = kEmblem;
  options.design.accent = "#ff8a2b";
  options.font_path = kFont;
  options.bold_font_path = kBoldFont;
  options.log = [](const std::string &line) {
    x2_log_info("install setup: %s\n", line.c_str());
  };
  return options;
}

void refuse(setup_ui::Session &session, const std::string &reason,
            std::string title) {
  const std::size_t line = reason.find('\n');
  setup_ui::Refusal refusal;
  refusal.title = std::move(title);
  refusal.details =
      line == std::string::npos
          ? std::string{"The XMen2.exe needed:"} + X2_ACCEPTED_GAME_FILES
          : reason.substr(line + 1);
  session.reset();
  session.refuse(reason.substr(0, line), std::move(refusal));
}

void show_copy(setup_ui::Session &session, std::uint64_t copied,
               std::uint64_t total) {
  /* setup-ui takes a share of exactly 0 for no copy at all. */
  const double share =
      total ? static_cast<double>(copied) / static_cast<double>(total) : 0.0;
  session.set_progress(std::max(share, 1e-6),
                       total ? amount(copied) + " of " + amount(total) : "");
}

} // namespace x2::native::install_look
