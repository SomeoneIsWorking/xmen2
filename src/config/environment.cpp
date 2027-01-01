#include "environment.h"

#include "../native/platform_strings.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace x2::config {

namespace {

#if defined(_WIN32)
// _putenv_s updates the CRT copy getenv reads and the process block a child
// inherits; an empty value removes the variable.
int environment_set(const char *name, const char *value, int overwrite) {
  if (!overwrite && getenv(name)) {
    return 0;
  }
  return _putenv_s(name, value) == 0 ? 0 : -1;
}
int environment_unset(const char *name) {
  return _putenv_s(name, "") == 0 ? 0 : -1;
}
#else
int environment_set(const char *name, const char *value, int overwrite) {
  return setenv(name, value, overwrite);
}
int environment_unset(const char *name) { return unsetenv(name); }
#endif

} // namespace

namespace {
const char *const k_override_names[] = {
    "DISPLAY",
    "GAME_PC_DIR",
    "X2_ASSETS",
    "X2_BOOT_CMD_TRACE",
    "X2_BOOT_MAP",
    "X2_DRAW_OBJ",
    "X2_DRAW_RANGE",
    "X2_DRAW_TEXTURES",
    "X2_EPCOUNT",
    "X2_EXIT_RING",
    "X2_FILES",
    "X2_FMV_PROBE",
    "X2_FRAME_DUMP",
    "X2_FRAME_TABLE",
    "X2_GPU_DEBUG",
    "X2_HEARTBEAT",
    "X2_HOTEP",
    "X2_INPUT_FIFO",
    "X2_INPUT_SCRIPT",
    "X2_LIGHTLOG",
    "X2_LIGHT_ADDR",
    "X2_LIGHT_DUMP",
    "X2_LIGHT_DUMP_MIN",
    "X2_LIGHT_DUMP_SKIP",
    "X2_LIGHT_RAW",
    "X2_LIGHT_SURVEY",
    "X2_LIGHT_SURVEY_EVERY",
    "X2_MATERIAL_DUMP",
    "X2_MAX_FRAMES",
    "X2_NATIVE_FMV",
    "OPENSU_PORT_SOCKET",
    "X2_PAD_GLYPH_PROBE",
    "X2_PHYS_MB",
    "X2_PROFILE",
    "X2_PROMPT_GLYPHS",
    "X2_QUANTUM",
    "X2_SAVE_DIR",
    "X2_SAVE_TRACE",
    "X2_SB_DUMP",
    "X2_SCRIPTS",
    "X2_SECURITY_WATCH",
    "X2_SELECTOR_PROBE",
    "X2_SELECTOR_TEXTURE",
    "X2_SHOT",
    "X2_SHOT_AFTER_FILE",
    "X2_SHOT_EVERY",
    "X2_SHOT_KEEP",
    "X2_SHOT_MIN_DRAWS",
    "X2_SHOT_VS",
    "X2_SPIN",
    "X2_STACKCHECK",
    "X2_TEXTURE_LEVELS",
    "X2_TEXTURE_LUMA",
    "X2_TEXTURE_LUMA_ALL",
    "X2_TEXTURE_PROBE",
    "X2_TEXT_SCALE",
    "X2_UNBOUNDED",
    "X2_UNPACED",
    "X2_VERBOSE",
    "X2_VIRTUAL_PAD",
    "X2_VIRTUAL_PAD_DEVICE",
    "X2_VIRTUAL_PAD_ID",
    "VK_DRIVER_FILES",
    "VK_ICD_FILENAMES",
    "X2_VSCONST",
    "X2_WATCH",
    "X2_WATCH_LOG",
    "X2_WATCH_MEM",
    "X2_WATCH_MAX",
    "X2_WATCH_SELFTEST",
    "X2_FAULT",
    "X2_FAULT_STACK",
    "X2_FAULT_SELFTEST",
    "SDL_AUDIODRIVER",
    "X2_LOG_DIR",
    "RECOMPLAUNCHER_DATA",
};
/* Positional, so a name added out of step with the enum shifts every later one.
 */
static_assert(std::size(k_override_names) ==
              static_cast<std::size_t>(ConfigOverride::Count));
} // namespace

const char *config_override_name(ConfigOverride variable) {
  const auto index = static_cast<int>(variable);
  if (index < 0 || index >= static_cast<int>(ConfigOverride::Count))
    return NULL;
  return k_override_names[index];
}

const char *config_override_get(ConfigOverride variable) {
  const char *name = config_override_name(variable);
  return name ? getenv(name) : NULL;
}

int config_override_set(ConfigOverride variable, const char *value,
                        int overwrite) {
  const char *name = config_override_name(variable);
  return name && value ? environment_set(name, value, overwrite) : -1;
}

int config_override_unset(ConfigOverride variable) {
  const char *name = config_override_name(variable);
  return name ? environment_unset(name) : -1;
}

int config_override_from_name(const char *name, ConfigOverride *variable) {
  if (!name || !variable)
    return 0;
  for (int index = 0; index < static_cast<int>(ConfigOverride::Count);
       ++index) {
    if (strcmp(name, k_override_names[index]) == 0) {
      *variable = static_cast<ConfigOverride>(index);
      return 1;
    }
  }
  return 0;
}

namespace {

/* NAME=VALUE, the way both ABIs hand them out. */
std::vector<std::string> &guest_environment() {
  static std::vector<std::string> entries;
  return entries;
}

/* Windows compares names without case. */
std::vector<std::string>::iterator guest_environment_find(const char *name) {
  const size_t length = strlen(name);
  std::vector<std::string> &entries = guest_environment();
  return std::find_if(entries.begin(), entries.end(),
                      [name, length](const std::string &entry) {
                        return entry.size() > length && entry[length] == '=' &&
                               strncasecmp(entry.c_str(), name, length) == 0;
                      });
}

} // namespace

const char *guest_environment_get(const char *name) {
  if (!name || !name[0])
    return NULL;
  const auto entry = guest_environment_find(name);
  return entry == guest_environment().end()
             ? NULL
             : entry->c_str() + strlen(name) + 1u;
}

int guest_environment_set(const char *name, const char *value) {
  if (!name || !name[0] || strchr(name, '='))
    return -1;
  std::vector<std::string> &entries = guest_environment();
  const auto entry = guest_environment_find(name);
  if (entry != entries.end())
    entries.erase(entry);
  if (value && value[0])
    entries.push_back(std::string(name) + "=" + value);
  return 0;
}

void guest_environment_visit(GuestEnvironmentVisitor visitor, void *user) {
  if (!visitor)
    return;
  for (const std::string &entry : guest_environment())
    visitor(entry.c_str(), user);
}

} // namespace x2::config
