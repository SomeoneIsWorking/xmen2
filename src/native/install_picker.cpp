#include "x2_log.h"
/* The player's PC installation: judging a selection (executable, folder or
 * ZIP) and the remembered directory in the port's user
 * configuration. The first-run screen that uses these is install_setup. */
#include "../config/config_directory.h"
#include "host_files.h"
#include "install_archive.h"
#include "install_picker.h"
#include "install_validation.h"

#include "platform_strings.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>

#include <lucent/zip.h>

namespace x2::native {

#define X2_INSTALL_PATH_SIZE 4096

namespace {

int copy_string(char *destination, size_t capacity, const char *source) {
  size_t length;
  if (!destination || !source)
    return 0;
  length = strlen(source);
  if (!length || length >= capacity)
    return 0;
  memcpy(destination, source, length + 1);
  return 1;
}

} // namespace

int install_picker_directory_from_executable(const char *path, char *directory,
                                             unsigned capacity) {
  const char *slash;
  struct stat info;
  size_t length;

  if (!path || !directory || capacity < 2 || host_stat(path, &info) != 0 ||
      !S_ISREG(info.st_mode))
    return 0;
  slash = strrchr(path, '/');
#if defined(_WIN32)
  /* Windows hands back either separator, often both in one path. */
  const char *backslash = strrchr(path, '\\');
  if (backslash && (!slash || backslash > slash))
    slash = backslash;
#endif
  if (!slash || slash == path || strcasecmp(slash + 1, "XMen2.exe") != 0)
    return 0;
  if (!x2::native::install_validate_executable(path, NULL, 0))
    return 0;
  length = (size_t)(slash - path);
  if (!length || length >= capacity)
    return 0;
  memcpy(directory, path, length);
  directory[length] = 0;
  return 1;
}

namespace {

int preference_path(char *path, size_t capacity) {
  const char *base = x2::config::config_directory();
  int written;
  if (!base || !x2::config::config_directory_ensure())
    return 0;
  written = snprintf(path, capacity, "%s/install-path.txt", base);
  return written > 0 && (size_t)written < capacity;
}

int is_zip_path(const char *path) {
  const char *extension = strrchr(path, '.');
  return extension && strcasecmp(extension, ".zip") == 0;
}

bool is_directory(const char *path) {
  struct stat info;
  return path && host_stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

/* Every XMen2.exe below `folder`; unreadable subdirectories are skipped and
   the depth bound stops a symbolic-link cycle. */
void find_executables(const std::string &folder, std::string &found,
                      unsigned &matches, int depth = 0) {
  HostDirectory *listing = depth < 32 ? host_opendir(folder.c_str()) : nullptr;
  if (!listing)
    return;
  while (const char *entry = host_readdir(listing)) {
    if (!strcmp(entry, ".") || !strcmp(entry, ".."))
      continue;
    const std::string path = folder + "/" + entry;
    struct stat info;
    if (host_stat(path.c_str(), &info) != 0)
      continue;
    if (S_ISDIR(info.st_mode)) {
      find_executables(path, found, matches, depth + 1);
    } else if (S_ISREG(info.st_mode) && strcasecmp(entry, "XMen2.exe") == 0) {
      found = path;
      matches++;
    }
  }
  host_closedir(listing);
}

int directory_from_folder(const char *folder, char *directory,
                          unsigned capacity, char *reason,
                          size_t reason_capacity) {
  std::string found;
  unsigned matches = 0;
  if (!is_directory(folder)) {
    snprintf(reason, reason_capacity, "Cannot inspect the selected folder.");
    return 0;
  }
  find_executables(folder, found, matches);
  if (matches != 1) {
    snprintf(reason, reason_capacity,
             "That folder must contain exactly one XMen2.exe, including in its "
             "subfolders.");
    return 0;
  }
  if (!x2::native::install_validate_executable(found.c_str(), reason,
                                               reason_capacity))
    return 0;
  return install_picker_directory_from_executable(found.c_str(), directory,
                                                  capacity);
}

int directory_from_selection(const char *selection, char *directory,
                             unsigned capacity, char *reason,
                             size_t reason_capacity,
                             const char *archive_destination,
                             const InstallArchiveProgress &progress) {
  if (!selection || !*selection) {
    snprintf(reason, reason_capacity, "No XMen2.exe or ZIP was selected.");
    return 0;
  }
  if (is_directory(selection)) {
    return directory_from_folder(selection, directory, capacity, reason,
                                 reason_capacity);
  }
  if (!is_zip_path(selection)) {
    if (!x2::native::install_validate_executable(selection, reason,
                                                 reason_capacity))
      return 0;
    if (install_picker_directory_from_executable(selection, directory,
                                                 capacity))
      return 1;
    snprintf(reason, reason_capacity,
             "That file is not XMen2.exe. Choose the executable or a ZIP "
             "containing exactly one XMen2.exe.");
    return 0;
  }

  char executable[X2_INSTALL_PATH_SIZE];
  const int extracted = archive_destination
                            ? x2::native::install_archive_prepare_to(
                                  selection, archive_destination, executable,
                                  sizeof executable, reason, reason_capacity, progress)
                            : x2::native::install_archive_prepare(
                                  selection, executable, sizeof executable,
                                  reason, reason_capacity, progress);
  if (!extracted || !install_picker_directory_from_executable(
                        executable, directory, capacity)) {
    if (!reason[0])
      snprintf(reason, reason_capacity,
               "That ZIP did not produce a usable XMen2.exe.");
    return 0;
  }
  return 1;
}

} // namespace

int install_picker_resolve_selection(const char *selection,
                                     const char *archive_destination,
                                     char *directory, unsigned capacity,
                                     char *reason, unsigned reason_capacity,
                                     const InstallArchiveProgress &progress) {
  if (!directory || capacity < 2 || !reason || reason_capacity < 2)
    return 0;
  directory[0] = 0;
  reason[0] = 0;
  return directory_from_selection(selection, directory, capacity, reason,
                                  reason_capacity, archive_destination, progress);
}

int install_picker_saved_directory(char *directory, unsigned capacity) {
  char path[X2_INSTALL_PATH_SIZE];
  if (!preference_path(path, sizeof path))
    return 0;
  std::string saved;
  std::ifstream file(path);
  if (!std::getline(file, saved))
    return 0;
  if (saved.ends_with('\r'))
    saved.pop_back();
  if (saved.empty())
    return 0;
  saved += "/XMen2.exe";
  return install_picker_directory_from_executable(saved.c_str(), directory,
                                                  capacity);
}

void install_picker_remember_directory(const char *directory) {
  char path[X2_INSTALL_PATH_SIZE];
  FILE *file;
  if (!directory || !preference_path(path, sizeof path))
    return;
  file = fopen(path, "w");
  if (!file) {
    x2_log_error("install picker: could not remember installation: %s\n",
                 strerror(errno));
    return;
  }
  fprintf(file, "%s\n", directory);
  fclose(file);
}

} // namespace x2::native
