#pragma once

#include "host_files.h"

#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace x2::native {

/*
 * The files a package of the game's names.
 *
 * Packages/generated/ holds one package for each level, hero and menu, and the
 * game reads it before it loads what it lists, one file at a time. Its names
 * have no extension, and some leave out the folder their kind lives in
 * ("char/terror/p1_power" is Effects/char/terror/p1_power.XMLB). The folders
 * themselves settle both, and the letters' case.
 */
class PackageFiles {
public:
  /* Whether `relative`, a path of the tree, is a package. */
  static bool is_package(std::string_view relative);
  /* The names in a package's bytes, in its order; some name no file. */
  static std::vector<std::string> names(std::string_view package);

  /* The files `name` stands for in the game folder that holds `package`, as
     paths of the tree with their real case. */
  std::vector<std::string> find(HostFileTree &tree, std::string_view package,
                                const std::string &name);

private:
  /* A folder's names by their lower case without the extension. */
  using Folder = std::unordered_multimap<std::string, std::string>;

  const Folder &folder(HostFileTree &tree, const std::string &relative);

  std::mutex lock_;
  /* The game's own folders do not change while it runs. */
  std::unordered_map<std::string, Folder> folders_;
};

} // namespace x2::native
