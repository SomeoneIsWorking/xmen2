#include "registry_open_keys.h"

#include "kept_state.h"
#include "x2_log.h"

#include <algorithm>
#include <deque>
#include <string>

namespace x2::native {
namespace {

constexpr uint32_t kFirstHandle = 0x0E000000u;
/* So many at once say that the guest closes none. */
constexpr size_t kMany = 32;

/* Closed ones are empty. */
std::deque<std::string> g_paths;

std::string *path_of(uint32_t handle) {
  const uint32_t index = handle - kFirstHandle;
  return index < g_paths.size() && !g_paths[index].empty() ? &g_paths[index]
                                                           : nullptr;
}

void open_keys_state(kept::Stream &stream) {
  auto count = static_cast<uint32_t>(g_paths.size());
  stream.count(count);
  g_paths.resize(count);
  for (std::string &path : g_paths) {
    stream.text(path);
  }
}
X2_KEEP_BY(open_keys_state);

} // namespace

uint32_t registry_key_open(const char *path) {
  auto place = std::ranges::find(g_paths, std::string());
  if (place == g_paths.end()) {
    if (g_paths.size() == kMany) {
      x2_log_error("advapi32: more than %zu registry keys are open at once -- "
                   "the guest is not calling RegCloseKey; the leak is counted "
                   "at exit.\n",
                   kMany);
    }
    place = g_paths.emplace(place);
  }
  *place = path;
  return kFirstHandle + static_cast<uint32_t>(place - g_paths.begin());
}

const char *registry_key_path(uint32_t handle) {
  const std::string *path = path_of(handle);
  return path ? path->c_str() : nullptr;
}

void registry_key_close(uint32_t handle) {
  if (std::string *path = path_of(handle)) {
    path->clear();
  }
}

size_t registry_keys_open() {
  return static_cast<size_t>(std::ranges::count_if(
      g_paths, [](const std::string &path) { return !path.empty(); }));
}

} // namespace x2::native
