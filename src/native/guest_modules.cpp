#include "guest_modules.h"
#include "x2_log.h"

#include "host_files.h"
#include "install_requirements.h"
#include "x86rt_native.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * One X86Module per image, with storage that outlives the call: the dispatcher
 * keeps the pointers on a list rather than copying them.
 *
 * `base` is filled in by the mapping loop and `preferred` by the PE header it
 * reads there. Both are zero here on purpose -- a module that was never mapped
 * must not look like one mapped at address 0, which is a real guest address.
 */
#define X2_GUEST_MODULE_CAPACITY                                               \
  (X2_INSTALL_REQUIRED_IMAGE_COUNT + X2_INSTALL_OPTIONAL_IMAGE_COUNT)
static X86Module g_module[X2_GUEST_MODULE_CAPACITY];
static uint32_t g_base[X2_GUEST_MODULE_CAPACITY];

namespace x2::native {

int guest_modules_register(const char *install_dir) {
  unsigned i, n = 0;
  for (i = 0; i < X2_INSTALL_REQUIRED_IMAGE_COUNT; i++) {
    const char *name = x2_install_required_images[i];
    if (!name || !*name) {
      x2_log_error("guest_modules: entry %u of the required-image "
                   "list is empty, so the inventory would be short by "
                   "one module and nothing would say which\n",
                   i);
      return 1;
    }
    g_module[n].name = name;
    g_module[n].base = &g_base[n];
    x86_module_register(&g_module[n]);
    n++;
  }
  /* An optional image is mapped when it is there, so the engine's library
     sweep finds it loaded exactly as on Windows, and left out when it is
     not, which the sweep never notices: it only loads what it lists. */
  for (i = 0; i < X2_INSTALL_OPTIONAL_IMAGE_COUNT; i++) {
    const char *name = x2_install_optional_images[i];
    char path[4096];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", install_dir, name);
    if (host_stat(path, &st) != 0) {
      if (errno == ENOENT) {
        x2_log_info("guest_modules: %s is not in the install; the game does "
                    "not use it, so it is not mapped\n",
                    name);
        continue;
      }
      x2_log_error("guest_modules: cannot inspect %s: %s\n", path,
                   strerror(errno));
      return 1;
    }
    g_module[n].name = name;
    g_module[n].base = &g_base[n];
    x86_module_register(&g_module[n]);
    n++;
  }
  return 0;
}

} // namespace x2::native
