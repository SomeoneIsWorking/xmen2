#include "package_files.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace x2::native {
namespace {

constexpr std::string_view kPackages = "packages/generated/";
constexpr std::string_view kPackageEnd = ".pkgb";
/* Where a name without its folder can be. */
constexpr std::array<std::string_view, 5> kKinds = {
    "", "effects/", "actors/", "data/fightstyles/", "ui/hud/characters/"};
constexpr size_t kShortestName = 3;

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return out;
}

bool has_extension(const std::string &name) {
  return name.find('.') != std::string::npos;
}

bool printable(char c) { return c >= ' ' && c <= '~'; }

} // namespace

bool PackageFiles::is_package(std::string_view relative) {
  const std::string path = lower(relative);
  return path.ends_with(kPackageEnd) &&
         path.find(kPackages) != std::string::npos;
}

/* The file is a tree of offsets followed by its zero-ended strings; the
   strings are all that is needed. */
std::vector<std::string> PackageFiles::names(std::string_view package) {
  std::vector<std::string> found;
  size_t at = 0;
  while (at < package.size()) {
    size_t end = at;
    while (end < package.size() && printable(package[end]))
      end++;
    if (end - at >= kShortestName && end < package.size() &&
        package[end] == '\0') {
      std::string name(package.substr(at, end - at));
      std::replace(name.begin(), name.end(), '\\', '/');
      found.push_back(std::move(name));
    }
    at = end + 1;
  }
  return found;
}

const PackageFiles::Folder &PackageFiles::folder(HostFileTree &tree,
                                                 const std::string &relative) {
  {
    const std::lock_guard<std::mutex> hold(lock_);
    const auto known = folders_.find(relative);
    if (known != folders_.end())
      return known->second;
  }
  std::vector<std::string> names;
  Folder folder;
  if (tree.list(relative, names) == 0)
    for (std::string &name : names) {
      std::string key = lower(name.substr(0, name.rfind('.')));
      folder.emplace(std::move(key), std::move(name));
    }
  const std::lock_guard<std::mutex> hold(lock_);
  return folders_.try_emplace(relative, std::move(folder)).first->second;
}

std::vector<std::string> PackageFiles::find(HostFileTree &tree,
                                            std::string_view package,
                                            const std::string &name) {
  std::vector<std::string> files;
  const size_t root = lower(package).find(kPackages);
  if (root == std::string::npos)
    return files;
  for (const std::string_view kind : kKinds) {
    const std::string wanted = std::string(kind) + lower(name);
    /* Ends in a slash, or is the tree's root. */
    std::string at(package.substr(0, root));
    const auto entries = [&](const std::string &key) {
      return folder(tree, at.substr(0, at.empty() ? 0 : at.size() - 1))
          .equal_range(key);
    };
    size_t from = 0;
    bool there = true;
    for (size_t slash = wanted.find('/'); there && slash != std::string::npos;
         slash = wanted.find('/', from)) {
      auto [entry, end] = entries(wanted.substr(from, slash - from));
      while (entry != end && has_extension(entry->second))
        ++entry;
      there = entry != end;
      if (there)
        at += entry->second + "/";
      from = slash + 1;
    }
    if (!there)
      continue;
    auto [entry, end] = entries(wanted.substr(from));
    for (; entry != end; ++entry)
      if (has_extension(entry->second))
        files.push_back(at + entry->second);
  }
  return files;
}

} // namespace x2::native
