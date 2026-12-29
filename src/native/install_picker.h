#pragma once

#include "install_archive.h"

namespace x2::native {

/* The remembered installation directory, when it still holds a valid
 * XMen2.exe. Returns 1 and fills `directory`, else 0. */
int install_picker_saved_directory(char *directory, unsigned capacity);

/* Remember an accepted installation directory in the user configuration. */
void install_picker_remember_directory(const char *directory);

/* Pure validation seam used by the shipping picker and its focused test. */
int install_picker_directory_from_executable(const char *path, char *directory,
                                             unsigned capacity);

/* Validate a player selection for a platform whose first-run UI is outside
 * SDL. ZIP installs are extracted into the supplied fresh private destination;
 * folder installs ignore that argument. The caller publishes the returned
 * directory only on success. `progress` is told how far a ZIP is unpacked. */
int install_picker_resolve_selection(const char *selection,
                                     const char *archive_destination,
                                     char *directory, unsigned capacity,
                                     char *reason, unsigned reason_capacity,
                                     const InstallArchiveProgress &progress = {});

} // namespace x2::native
