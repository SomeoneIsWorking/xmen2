#pragma once

#include <cstdint>
#include <functional>

namespace x2::native {

/* Told the bytes written so far and in all while a ZIP is unpacked. One that
 * throws ends the unpacking as a failure, with nothing left behind. */
using InstallArchiveProgress =
    std::function<void(uint64_t expanded_bytes, uint64_t total_expanded_bytes)>;

/* Extract a selected ZIP into a prepared user-data tree, validate the unique
 * XMen2.exe, and atomically replace the earlier accepted ZIP extraction. The
 * previous valid tree survives every preparation failure. */
int install_archive_prepare(const char *archive, char *executable,
                            unsigned executable_capacity, char *reason,
                            unsigned reason_capacity,
                            const InstallArchiveProgress &progress = {});

/* As above, but lets a platform-owned transaction choose an adjacent private
 * destination. The caller supplies a fresh leaf and only publishes it after
 * the complete title install has validated. */
int install_archive_prepare_to(const char *archive, const char *destination,
                               char *executable, unsigned executable_capacity,
                               char *reason, unsigned reason_capacity,
                               const InstallArchiveProgress &progress = {});

/* Browser OPFS cannot rename directories. Extract into a fresh, unpublished
 * directory; the web owner marks it ready only after title validation passes.
 */
int install_archive_extract_unpublished(
    const char *archive, const char *destination, char *executable,
    unsigned executable_capacity, char *reason, unsigned reason_capacity,
    const InstallArchiveProgress &progress = {});

} // namespace x2::native
