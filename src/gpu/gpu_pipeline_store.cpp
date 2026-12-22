#include "gpu_pipeline_store.h"

#ifdef X2_WITH_SDL
#include "../native/host_files.h"
#include "../native/shell32.h"
#include "../native/x2_log.h"
#include "gpu_pipeline_warmup.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>

namespace x2::gpu {
namespace {

static_assert(std::is_trivially_copyable_v<PipeKey>);

/* One line per pipeline, as PipelineWarmup::text writes it. To add to it,
   play, then copy the lines of derived/pipelines.txt here. */
constexpr std::string_view kShipped =
#include "gpu_pipeline_seed.inc"
    ;

PipelineWarmup &warmup() {
  static PipelineWarmup instance(sizeof(PipeKey));
  return instance;
}

std::string bytes_of(const PipeKey &key) {
  return {reinterpret_cast<const char *>(&key), sizeof key};
}

std::string folder() {
  const char *saves = native::save_dir();
  return saves != nullptr && saves[0] != '\0' ? std::string(saves) + "/derived"
                                              : std::string();
}

std::string read_list(const std::string &path) {
  std::string text;
  if (FILE *file = native::host_fopen(path.c_str(), "rb")) {
    char chunk[4096];
    std::size_t got = 0;
    while ((got = std::fread(chunk, 1, sizeof chunk, file)) > 0) {
      text.append(chunk, got);
    }
    std::fclose(file);
  }
  return text;
}

/* Written whole and swapped in, so a stop half way leaves the old list. */
bool write_list(const std::string &path, const std::string &text) {
  const std::string pending = path + ".part";
  FILE *file = native::host_fopen(pending.c_str(), "wb");
  if (file == nullptr) {
    return false;
  }
  const bool written =
      std::fwrite(text.data(), 1, text.size(), file) == text.size();
  const bool closed = std::fclose(file) == 0;
  return written && closed &&
         native::host_replace(pending.c_str(), path.c_str()) == 0;
}

} // namespace

void pipeline_store_start(
    SDL_GPUGraphicsPipeline *(*build)(const PipeKey *key)) {
#ifdef __EMSCRIPTEN__
  /* A page's GPU device belongs to the thread that made it. */
  (void)build;
#else
  if (!warmup().add(kShipped)) {
    x2_log_error("gpu: the shipped pipeline list is not for this build's "
                 "pipelines; nothing from it is built ahead.\n");
  }
  if (const std::string at = folder(); !at.empty()) {
    const std::string text = read_list(at + "/pipelines.txt");
    if (!text.empty() && !warmup().add(text)) {
      x2_log_info("gpu: the list of pipelines beside the saves is from "
                  "another version; it is started again.\n");
    }
  }
  warmup().start([build](const std::string &bytes) -> void * {
    PipeKey key;
    std::memcpy(&key, bytes.data(), sizeof key);
    return build(&key);
  });
#endif
}

SDL_GPUGraphicsPipeline *pipeline_store_take(const PipeKey &key) {
  return static_cast<SDL_GPUGraphicsPipeline *>(warmup().take(bytes_of(key)));
}

void pipeline_store_learn(const PipeKey &key) {
  if (!warmup().learn(bytes_of(key))) {
    return;
  }
  const std::string at = folder();
  if (at.empty()) {
    return;
  }
  if ((native::host_mkdir(at.c_str(), 0755) != 0 && errno != EEXIST) ||
      !write_list(at + "/pipelines.txt", warmup().text())) {
    x2_log_error("gpu: cannot write %s/pipelines.txt: %s; this pipeline is "
                 "built during play again next time.\n",
                 at.c_str(), std::strerror(errno));
  }
}

std::vector<SDL_GPUGraphicsPipeline *> pipeline_store_stop() {
  std::vector<SDL_GPUGraphicsPipeline *> left;
  for (void *pipeline : warmup().stop()) {
    left.push_back(static_cast<SDL_GPUGraphicsPipeline *>(pipeline));
  }
  return left;
}

} // namespace x2::gpu
#endif
