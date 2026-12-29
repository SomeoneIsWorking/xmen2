#include "control_options_route.hpp"

#include "control.h"
#include "control_query.h"
#include "json_string.h"
#include "mods_page.hpp"
#include "options_screen.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace x2::control {

void options_route(x2::native::Socket fd, const char *query) {
  std::array<char, 64> key{};
  std::array<char, 8> direction{};
  const native::PortOptionRow *row =
      control_query_arg(query, "choose", key.data(), key.size()) != 0
          ? native::port_option_row(key.data())
          : nullptr;
  if (row == nullptr) {
    control_reply_text(fd, 400, "Bad Request",
                       "GET /options?choose=<row>[&direction=-1]; \"%s\" is no "
                       "row\n",
                       key.data());
    return;
  }
  const bool back = control_query_arg(query, "direction", direction.data(),
                                      direction.size()) != 0 &&
                    direction[0] == '-';
  native::options_screen_ask(*row, back ? -1 : 1);
  control_reply_text(fd, 200, "OK", "%s is chosen at the next draw\n",
                     row->key.c_str());
}

void mods_route(x2::native::Socket fd, const char *query) {
  std::array<char, 1024> path{};
  if (control_query_arg(query, "add", path.data(), path.size()) != 0) {
    native::mods_page_add(path.data());
  }
  std::string body = "{\"mods\":[";
  for (std::size_t i = 0; const auto mod = native::mods_page_row(i); ++i) {
    body += i == 0u ? "" : ",";
    body += "{\"name\":" + native::json_string(mod->name) +
            ",\"on\":" + (mod->on ? "true}" : "false}");
  }
  body += "],\"text\":" + native::json_string(native::mods_page_text()) + "}\n";
  control_reply_json(fd, 200, "OK", body.c_str(), body.size());
}

} // namespace x2::control
