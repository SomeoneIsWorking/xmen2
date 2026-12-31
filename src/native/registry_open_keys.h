#pragma once

#include <cstddef>
#include <cstdint>

/*
 * The registry keys the guest holds open, by handle. The table grows: the game
 * opens more than 32 keys and never closes them, and Windows has no small limit
 * (issue 54).
 */
namespace x2::native {

/* A handle for `path`. */
uint32_t registry_key_open(const char *path);
/* The path behind a handle, or null for one that names nothing. */
const char *registry_key_path(uint32_t handle);
void registry_key_close(uint32_t handle);
/* How many are open. */
size_t registry_keys_open();

} // namespace x2::native
