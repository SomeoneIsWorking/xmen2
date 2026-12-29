#include "install_archive.h"
#include "install_zip_fixture.hpp"
#include "process_environment.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

namespace {

using install_fixture::complete_install;
using install_fixture::write_archive;

std::string read_file(const std::filesystem::path &path) {
  std::ifstream input(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input),
                     std::istreambuf_iterator<char>());
}

std::string valid_executable(std::string_view marker) {
  return install_fixture::executable().append(marker);
}

bool contains_marker(const std::filesystem::path &path,
                     std::string_view marker) {
  return read_file(path).find(marker) != std::string::npos;
}

} // namespace

int main() {
  const std::filesystem::path root =
      std::filesystem::current_path() / "install-archive-test";
  const std::filesystem::path config = root / "config";
  const std::filesystem::path archive = root / "selected.zip";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  process_environment_set("XDG_CONFIG_HOME", config.string().c_str());

  char executable[4096];
  char reason[512];
  auto old_install = complete_install("Old/Sub", valid_executable("old"));
  old_install.emplace_back("Old/stale.txt", "stale");
  write_archive(archive, old_install);
  if (!x2::native::install_archive_prepare(archive.string().c_str(), executable,
                                           sizeof executable, reason,
                                           sizeof reason) ||
      !contains_marker(executable, "old")) {
    std::cerr << "initial archive preparation failed: " << reason << "\n";
    return 1;
  }
  const std::filesystem::path accepted_root = std::filesystem::path(executable)
                                                  .parent_path()
                                                  .parent_path()
                                                  .parent_path();
  if (!std::filesystem::is_regular_file(accepted_root / "Old/stale.txt")) {
    std::cerr << "initial archive was not extracted completely\n";
    return 1;
  }

  write_archive(archive, complete_install("New/Deep", valid_executable("new")));
  if (!x2::native::install_archive_prepare(archive.string().c_str(), executable,
                                           sizeof executable, reason,
                                           sizeof reason) ||
      !contains_marker(executable, "new") ||
      std::filesystem::exists(accepted_root / "Old/stale.txt")) {
    std::cerr << "replacement did not atomically discard stale files: "
              << reason << "\n";
    return 1;
  }
  const std::filesystem::path replacement = executable;

  const std::filesystem::path staged_destination =
      root / "staging/.x2-prepared";
  std::filesystem::create_directories(staged_destination.parent_path());
  if (!x2::native::install_archive_prepare_to(
          archive.string().c_str(), staged_destination.string().c_str(),
          executable, sizeof executable, reason, sizeof reason) ||
      !std::filesystem::path(executable)
           .string()
           .starts_with(staged_destination.string()) ||
      !contains_marker(executable, "new")) {
    std::cerr << "private staged extraction failed: " << reason << "\n";
    return 1;
  }

  const std::filesystem::path unpublished = root / "opfs-install";
  struct Progress {
    uint64_t done = 0;
    uint64_t total = 0;
    unsigned calls = 0;
  } progress;
  const auto on_progress = [&progress](uint64_t done, uint64_t total) {
    progress.done = done;
    progress.total = total;
    progress.calls++;
  };
  if (!x2::native::install_archive_extract_unpublished(
          archive.string().c_str(), unpublished.string().c_str(), executable,
          sizeof executable, reason, sizeof reason, on_progress) ||
      !std::filesystem::path(executable)
           .string()
           .starts_with(unpublished.string()) ||
      !contains_marker(executable, "new") ||
      std::filesystem::exists(unpublished.string() + ".lucent-stage") ||
      progress.calls == 0 || progress.total == 0 ||
      progress.done != progress.total) {
    std::cerr << "unpublished extraction failed: " << reason << "\n";
    return 1;
  }
  if (x2::native::install_archive_extract_unpublished(
          archive.string().c_str(), unpublished.string().c_str(), executable,
          sizeof executable, reason, sizeof reason) ||
      !contains_marker(unpublished / "New/Deep/XMen2.exe", "new")) {
    std::cerr << "unpublished extraction replaced an existing tree: " << reason
              << "\n";
    return 1;
  }

  write_archive(archive, {{"Broken/XMen2.exe", "invalid"}});
  if (x2::native::install_archive_prepare(archive.string().c_str(), executable,
                                          sizeof executable, reason,
                                          sizeof reason) ||
      !contains_marker(replacement, "new") ||
      std::filesystem::exists(accepted_root.string() + ".preparing")) {
    std::cerr << "invalid replacement damaged the accepted install: " << reason
              << "\n";
    return 1;
  }

  std::filesystem::remove_all(root);
  std::cout
      << "install_archive: atomic replacement and unpublished OPFS "
         "extraction passed; invalid ZIP preserves the accepted install\n";
  return 0;
}
