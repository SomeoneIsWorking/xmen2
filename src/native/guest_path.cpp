#include "guest_path.h"

#include "shell32.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

namespace x2::native {

namespace {

bool same_text(std::string_view a, std::string_view b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
    return std::tolower((unsigned char)x) == std::tolower((unsigned char)y);
  });
}

/* CON, NUL, COM1 and the rest open a device in every folder of Windows, with
   any extension. */
bool names_device(std::string_view component) {
  constexpr std::array<std::string_view, 6> kNames = {
      "con", "prn", "aux", "nul", "conin$", "conout$"};
  std::string_view stem = component.substr(0, component.find('.'));
  while (stem.ends_with(' '))
    stem.remove_suffix(1);
  for (const std::string_view name : kNames)
    if (same_text(stem, name))
      return true;
  if (stem.size() < 4 || (!same_text(stem.substr(0, 3), "com") &&
                          !same_text(stem.substr(0, 3), "lpt")))
    return false;
  /* COM1, or the superscript digit Windows takes for one. */
  const std::string_view number = stem.substr(3);
  return (number.size() == 1 && std::isdigit((unsigned char)number[0])) ||
         (unsigned char)number[0] >= 0x80;
}

} // namespace

bool guest_path_within(std::string_view relative, std::string_view folder) {
  return !folder.empty() && relative.size() >= folder.size() &&
         same_text(relative.substr(0, folder.size()), folder) &&
         (relative.size() == folder.size() || relative[folder.size()] == '/');
}

bool guest_path_is_drive(std::string_view path) {
  return path.size() >= 2 && std::isalpha((unsigned char)path[0]) &&
         path[1] == ':' &&
         path.find_first_not_of("\\/", 2) == std::string_view::npos;
}

GuestPath guest_path_of(std::string_view input) {
  bool saves = false;
  if (input.size() > 1 && input[1] == ':') {
    saves = std::toupper((unsigned char)input[0]) == X2_SAVE_DRIVE;
    input.remove_prefix(2);
  }

  std::vector<std::string_view> components;
  while (!input.empty()) {
    const std::size_t end = input.find_first_of("\\/");
    std::string_view component = input.substr(0, end);
    input.remove_prefix(end == std::string_view::npos ? input.size() : end + 1);
    if (component.empty() || component == ".")
      continue;
    if (component == "..") {
      if (!components.empty())
        components.pop_back();
      continue;
    }
    /* Windows drops these from the end of a name, so ".. " climbs and
       "x2native.conf." is x2native.conf. */
    while (component.ends_with('.') || component.ends_with(' '))
      component.remove_suffix(1);
    if (component.empty() ||
        component.find_first_of(std::string_view(":\0", 2)) !=
            std::string_view::npos ||
        names_device(component))
      return {};
    components.push_back(component);
  }
  if (saves &&
      (components.empty() || !same_text(components.front(), kGuestSaveFolder)))
    return {};

  GuestPath path{saves ? GuestRoot::Saves : GuestRoot::Install, {}};
  for (const std::string_view component : components) {
    if (!path.relative.empty())
      path.relative += '/';
    path.relative += component;
  }
  return path;
}

} // namespace x2::native
