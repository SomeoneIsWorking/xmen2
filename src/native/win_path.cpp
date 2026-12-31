#include "../config/environment.h"
#include "kept_state.h"
#include "x2_log.h"
/* Guest Windows path resolution, replacement packs, and file-open evidence.
 * Every native file consumer goes through this owner so CRT, KERNEL32, and
 * media decode cannot disagree on drive mapping or case folding. */
#include "win_path.h"

#include <lucent/cvar_c.h>

#include "guest_path.h"
#include "host_dir_cache.h"
#include "host_files.h"
#include "save_trace_runtime.h"
#include "shell32.h"

#include "platform_dirent.h"
#include "platform_posix.h"
#include "platform_strings.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <filesystem>
#include <string>

using x2::native::GuestPath;
using x2::native::GuestRoot;

#define ASSET_MAX 1024
#define WIN_PATH_MAX 1024

static char g_asset[ASSET_MAX][96];
static int g_nasset, g_asset_over, g_file_gate_hit;
static unsigned long g_opens_total, g_opens_failed, g_replaced;

static int files_traced(void) {
  static int on = -1;
  if (on < 0) {
    on = lucent_cvar_flag("files", 0) != 0;
    if (on)
      x2_log_error(
          "[FILE] tracing file operations (files=1). What this DOES "
          "show: every CreateFile-family call with its answer, and the "
          "FIRST open of each distinct name from any path including the "
          "CRT's fopen. What it does NOT show: repeat opens of a name "
          "already listed. Totals are in the shutdown report.\n");
  }
  return on;
}

void k32_file_trace(const char *operation, const char *guest_path,
                    const char *host_path, const char *outcome) {
  if (!files_traced())
    return;
  x2_log_error("[FILE] %-18s \"%s\"\n         -> \"%s\"  %s\n", operation,
               guest_path ? guest_path : "(null)",
               host_path ? host_path : "(null)", outcome);
}

/* `known_root` is an already validated host directory, not guest input.  It
 * keeps Android's resolver inside the app sandbox: an app may access its own
 * /data/user/... tree but cannot enumerate /data itself. */
static int resolve_case_insensitive(char *path, const char *known_root) {
  char resolved[WIN_PATH_MAX];
  char *component, *separator;
  size_t used;
  size_t root_size = 0;

  if (!path || !*path)
    return 0;
  if (known_root && *known_root) {
    root_size = strlen(known_root);
    while (root_size > 1 && known_root[root_size - 1] == '/')
      root_size--;
    if (strncmp(path, known_root, root_size) == 0 &&
        (path[root_size] == '\0' || path[root_size] == '/')) {
      if (root_size >= sizeof resolved)
        return 0;
      memcpy(resolved, known_root, root_size);
      resolved[root_size] = '\0';
      component = path + root_size;
      while (*component == '/')
        component++;
    } else {
      root_size = 0;
      component = path;
    }
  } else {
    component = path;
  }
  if (!root_size && path[0] == '/') {
    resolved[0] = '/';
    resolved[1] = '\0';
    component = path + 1;
  } else if (!root_size) {
    resolved[0] = '\0';
  }
  used = strlen(resolved);
  while (*component) {
    char matched[NAME_MAX + 1];
    size_t component_size;
    int found = 0;

    separator = strchr(component, '/');
    component_size =
        separator ? (size_t)(separator - component) : strlen(component);
    if (!component_size) {
      if (files_traced())
        x2_log_error(
            "[FILE] path resolver refused an empty component in \"%s\"\n",
            path);
      return 0;
    }
    {
      /* Through the cache rather than opendir/readdir here: in the browser
         each enumeration is a cross-thread round trip, and this loop ran one
         per component of every path the game opened. */
      const char *entry = host_dir_lookup(resolved[0] ? resolved : ".",
                                          component, component_size);
      if (entry) {
        snprintf(matched, sizeof matched, "%s", entry);
        found = 1;
      }
    }
    if (!found) {
      if (files_traced())
        x2_log_error("[FILE] path resolver found no \"%.*s\" under \"%s\"\n",
                     (int)component_size, component,
                     resolved[0] ? resolved : ".");
      return 0;
    }
    if (used && resolved[used - 1] != '/') {
      if (used + 1 >= sizeof resolved) {
        if (files_traced())
          x2_log_error(
              "[FILE] path resolver exceeded %u bytes resolving \"%s\"\n",
              (unsigned)sizeof resolved, path);
        return 0;
      }
      resolved[used++] = '/';
      resolved[used] = '\0';
    }
    if (used + component_size >= sizeof resolved) {
      if (files_traced())
        x2_log_error(
            "[FILE] path resolver exceeded %u bytes resolving \"%s\"\n",
            (unsigned)sizeof resolved, path);
      return 0;
    }
    memcpy(resolved + used, matched, component_size);
    used += component_size;
    resolved[used] = '\0';
    if (!separator)
      break;
    component = separator + 1;
  }
  snprintf(path, WIN_PATH_MAX, "%s", resolved);
  struct stat found;
  if (x2::native::host_stat(path, &found) == 0)
    return 1;
  if (files_traced())
    x2_log_error("[FILE] path resolver reached \"%s\" but access failed: %s\n",
                 path, strerror(errno));
  return 0;
}

/* A path no host call opens, makes or lists. */
static const char kNoPath[] = "";

static const char *host_path_under(const char *root, const char *relative) {
  static char path[WIN_PATH_MAX];
  const int length =
      snprintf(path, sizeof path, relative[0] ? "%s/%s" : "%s", root, relative);
  if (length < 0 || (size_t)length >= sizeof path)
    return kNoPath;
  resolve_case_insensitive(path, root);
  return path;
}

static const char *refused(const char *input, const char *why) {
  static int told;
  if (told < 12) {
    told++;
    x2_log_error("[FILE] \"%s\" is %s -- REFUSED.%s\n", input, why,
                 told == 12 ? " (further ones are silent)" : "");
  }
  return kNoPath;
}

/* Where the port's own folder lies in the install, for a player who keeps both
   together; "" when it does not. The install's paths must not lead to it. */
static const std::string &saves_in_install(const char *game) {
  static std::string checked, inside;
  if (checked == game)
    return inside;
  checked = game;
  std::error_code error;
  const auto root = std::filesystem::weakly_canonical(game, error);
  const auto saves =
      std::filesystem::weakly_canonical(x2::native::save_dir(), error);
  const auto relative = saves.lexically_relative(root);
  inside = relative.generic_string();
  if (error || inside == "." || inside.starts_with(".."))
    inside.clear();
  return inside;
}

const char *win_path(const char *input) {
  if (!input)
    return kNoPath;
  const GuestPath path = x2::native::guest_path_of(input);
  if (path.root == GuestRoot::Refused)
    return refused(input, "no file of the game's");
  if (path.root == GuestRoot::Saves)
    return host_path_under(x2::native::save_dir(), path.relative.c_str());
  const char *game = config_override_get(x2::config::ConfigOverride::GamePcDir);
  if (!game)
    game = ".";
  if (x2::native::guest_path_within(path.relative, saves_in_install(game)))
    return refused(input, "in the port's own folder");
  return host_path_under(game, path.relative.c_str());
}

const char *win_path_to_write(const char *input) {
  if (!input)
    return kNoPath;
  const GuestPath path = x2::native::guest_path_of(input);
  if (path.root != GuestRoot::Saves)
    return refused(input, "not in the game's save folder, and written to");
  return host_path_under(x2::native::save_dir(), path.relative.c_str());
}

static int contains_case_insensitive(const char *haystack, const char *needle) {
  size_t needle_size = strlen(needle), index;
  if (!needle_size)
    return 1;
  for (index = 0; haystack[index]; ++index) {
    size_t matched = 0;
    while (haystack[index + matched] && matched < needle_size &&
           tolower((unsigned char)haystack[index + matched]) ==
               tolower((unsigned char)needle[matched]))
      matched++;
    if (matched == needle_size)
      return 1;
  }
  return 0;
}

int k32_file_gate_open(void) {
  const char *wanted =
      config_override_get(x2::config::ConfigOverride::ShotAfterFile);
  return !wanted || !*wanted || g_file_gate_hit;
}

static char g_last_map[160];
X2_KEEP(g_last_map);

/* A map's scene: an .igb under a Maps directory, either separator. */
static int is_map_scene(const char *guest_path) {
  const size_t length = strlen(guest_path);
  return length > 4 && strcasecmp(guest_path + length - 4, ".igb") == 0 &&
         (contains_case_insensitive(guest_path, "maps\\") ||
          contains_case_insensitive(guest_path, "maps/"));
}

const char *k32_last_map_opened(void) { return g_last_map; }

static void note_asset(const char *guest_path, int succeeded,
                       const char *host_path) {
  int index;
  g_opens_total++;
  if (!succeeded)
    g_opens_failed++;
  if (!guest_path)
    return;
  if (succeeded && is_map_scene(guest_path))
    snprintf(g_last_map, sizeof g_last_map, "%s", guest_path);
  if (!g_file_gate_hit) {
    const char *wanted =
        config_override_get(x2::config::ConfigOverride::ShotAfterFile);
    if (wanted && *wanted && contains_case_insensitive(guest_path, wanted)) {
      g_file_gate_hit = 1;
      x2_log_error("[FILE] X2_SHOT_AFTER_FILE=\"%s\" matched "
                   "\"%s\" -- the scene gate is now OPEN.\n",
                   wanted, guest_path);
    }
  }
  for (index = 0; index < g_nasset; ++index)
    if (strcmp(g_asset[index], guest_path) == 0)
      return;
  if (g_nasset == ASSET_MAX) {
    g_asset_over++;
    return;
  }
  snprintf(g_asset[g_nasset++], sizeof(g_asset[0]), "%s", guest_path);
  if (files_traced())
    x2_log_error("[FILE] first open of \"%s\"\n"
                 "       -> \"%s\"%s\n",
                 guest_path, host_path ? host_path : "(null)",
                 succeeded ? "" : "  -- NOT FOUND");
}

void k32_asset_report(void) {
  int index;
  unsigned long enumerated = 0, hits = 0, misses = 0;
  x2_log_info(
      "  files: %lu open call(s) over %d distinct name(s)%s; %lu failed\n",
      g_opens_total, g_nasset,
      g_asset_over ? " (the name table is FULL -- some are not listed)" : "",
      g_opens_failed);
  host_dir_cache_stats(&enumerated, &hits, &misses);
  /* `enumerated` is the number that costs: in the browser each one is a
     filesystem round trip the caller blocks on. It climbing alongside `hits`
     means the cache is being invalidated faster than it is being used, which
     no timing would tell apart from the cache simply not helping. */
  x2_log_info("         path components resolved from %lu cached directory "
              "listing(s): %lu from memory, %lu had to enumerate\n",
              enumerated, hits, misses);
  if (config_override_get(x2::config::ConfigOverride::Assets))
    x2_log_info(
        "         X2_ASSETS=%s -- %lu name(s) were replaced from it%s\n",
        config_override_get(x2::config::ConfigOverride::Assets), g_replaced,
        g_replaced ? ""
                   : ". NONE: nothing the game opened had a "
                     "counterpart there, so this run drew the "
                     "shipped assets");
  if (!files_traced()) {
    x2_log_info("         set X2_FILES=1 to list them as they are opened.\n");
    return;
  }
  for (index = 0; index < g_nasset; ++index)
    x2_log_info("         %s\n", g_asset[index]);
}

static char g_generated_root[512];
static K32AssetDeriver g_deriver;

void k32_set_asset_deriver(K32AssetDeriver deriver) { g_deriver = deriver; }

void k32_set_generated_assets(const char *root) {
  snprintf(g_generated_root, sizeof g_generated_root, "%s", root ? root : "");
}

static const char *replacement_under(const char *root, const char *guest_path) {
  struct stat status;
  if (!root || !*root || !guest_path)
    return NULL;
  /* A pack stands in for the install, so only for a path that is in it. */
  GuestPath wanted = x2::native::guest_path_of(guest_path);
  if (wanted.root != GuestRoot::Install)
    return NULL;
  const char *path = host_path_under(root, wanted.relative.c_str());
  if (x2::native::host_stat(path, &status) == 0 && S_ISREG(status.st_mode))
    return path;
  for (char &c : wanted.relative)
    c = (char)tolower((unsigned char)c);
  path = host_path_under(root, wanted.relative.c_str());
  return x2::native::host_stat(path, &status) == 0 && S_ISREG(status.st_mode)
             ? path
             : NULL;
}

static const char *asset_replacement(const char *guest_path) {
  const char *path = replacement_under(
      config_override_get(x2::config::ConfigOverride::Assets), guest_path);
  if (!path && g_deriver)
    path = g_deriver(guest_path);
  return path ? path : replacement_under(g_generated_root, guest_path);
}

const char *k32_open_path(const char *guest_path, int for_write) {
  if (for_write)
    return win_path_to_write(guest_path);
  const char *replacement = asset_replacement(guest_path);
  return replacement ? replacement : win_path(guest_path);
}

int k32_open_replaced(const char *guest_path, int for_write) {
  return !for_write && asset_replacement(guest_path) != NULL;
}

void k32_open_note(const char *guest_path, int succeeded, int replaced,
                   const char *host_path) {
  note_asset(guest_path, succeeded, host_path);
  x2::save::save_trace_asset_open(guest_path, succeeded);
  if (!replaced || !succeeded)
    return;
  {
    static char reported[64][96];
    static int reported_count;
    int index;
    for (index = 0; index < reported_count; ++index)
      if (strcmp(reported[index], guest_path) == 0)
        return;
    if (reported_count < 64)
      snprintf(reported[reported_count++], sizeof(reported[0]), "%s",
               guest_path);
    g_replaced++;
    x2_log_error("assets: REPLACED \"%s\" with %s\n", guest_path, host_path);
  }
}
