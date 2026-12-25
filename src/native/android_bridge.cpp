#include "android_bridge.h"
#include "../config/environment.h"
#include "android_document_tree.h"
#include "d3d8_device.h"
#include "d3d8_drawcall.h"
#include "gpu_draw.h"
#include "gpu_draw_trace.h"
#include "handed_game.hpp"
#include "install_picker.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <utility>

#if defined(__ANDROID__)
#include <jni.h>

#include <android/log.h>
#include <cstdio>
#include <pthread.h>
#include <unistd.h>

#include <lucent/platform_c.h>

namespace {

char install_source[4096];

bool copy_string(char *destination, size_t capacity, const char *source) {
  if (capacity == 0)
    return false;
  if (!source || !source[0]) {
    destination[0] = 0;
    return true;
  }
  const size_t length = std::strlen(source);
  if (length >= capacity)
    return false;
  std::memcpy(destination, source, length + 1);
  return true;
}

bool read_string(JNIEnv *environment, jstring value, char *destination,
                 size_t capacity) {
  if (!value)
    return copy_string(destination, capacity, nullptr);
  const char *utf = environment->GetStringUTFChars(value, nullptr);
  if (!utf)
    return false;
  const bool copied = copy_string(destination, capacity, utf);
  environment->ReleaseStringUTFChars(value, utf);
  return copied;
}

bool is_map_character(char character) {
  return (character >= 'a' && character <= 'z') ||
         (character >= 'A' && character <= 'Z') ||
         (character >= '0' && character <= '9') || character == '.' ||
         character == '_' || character == '-';
}

bool valid_boot_map(const char *value) {
  if (!value || !value[0] || std::strlen(value) > 128 || value[0] == '/' ||
      std::strstr(value, ".."))
    return false;
  for (const char *cursor = value; *cursor; ++cursor) {
    const char character = *cursor;
    if (!is_map_character(character) && character != '/')
      return false;
  }
  return true;
}

/* This is intentionally a fixed diagnostic switch rather than an Activity
 * supplied environment map. The profiler is x86-runtime-specific and the
 * values give two useful heartbeats quickly without becoming player policy. */
bool configure_performance_trace(jboolean enabled) {
  if (enabled != JNI_TRUE) {
    config_override_unset(x2::config::ConfigOverride::HotEp);
    config_override_unset(x2::config::ConfigOverride::Heartbeat);
    return true;
  }
  return config_override_set(x2::config::ConfigOverride::HotEp, "4096", 1) ==
             0 &&
         config_override_set(x2::config::ConfigOverride::Heartbeat, "2", 1) ==
             0;
}

/* The first sufficiently busy frame captures the complete D3D8 state that
 * makes the visible menu backdrop. This keeps Android diagnostics specific to
 * an existing renderer instrument instead of accepting arbitrary environment.
 */
bool configure_draw_dump(jboolean enabled) {
  if (enabled == JNI_TRUE) {
    x2::gpu::gpu_draw_trace_arm_busy_frame(100u);
    d3d8_device_trace_texture_factor(1);
    gpu_draw_diagnostic_disable_depth(1);
    gpu_texture_request_format_support_report();
    __android_log_print(ANDROID_LOG_INFO, "XMen2",
                        "armed renderer busy-frame dump and TFACTOR trace");
  } else {
    x2::gpu::gpu_draw_trace_disarm_frame_dump();
    d3d8_device_trace_texture_factor(0);
    gpu_draw_diagnostic_disable_depth(0);
  }
  return true;
}

} // namespace

extern "C" JNIEXPORT jboolean JNICALL
Java_com_someoneisworking_xmen2_XMen2SetupActivity_nativeConfigureStorage(
    JNIEnv *environment, jclass, jstring data_directory, jstring source,
    jstring save_directory, jboolean trace_files, jboolean trace_performance,
    jboolean trace_draw_dump, jstring boot_map) {
  char source_path[sizeof install_source];
  char saves[sizeof install_source];
  char requested_boot_map[129];
  if (!read_string(environment, data_directory, source_path,
                   sizeof source_path) ||
      !configure_performance_trace(trace_performance) ||
      !configure_draw_dump(trace_draw_dump))
    return JNI_FALSE;
  if (!read_string(environment, boot_map, requested_boot_map,
                   sizeof requested_boot_map) ||
      (requested_boot_map[0] && !valid_boot_map(requested_boot_map)))
    return JNI_FALSE;
  if (!lucent_platform_set_user_data_directory(source_path))
    return JNI_FALSE;
  if (!read_string(environment, source, install_source, sizeof install_source))
    return JNI_FALSE;
  /* Saves and settings follow the player's install folder; the private root
   * keeps diagnostics, UI resources and runtime state. */
  if (!read_string(environment, save_directory, saves, sizeof saves))
    return JNI_FALSE;
  if (saves[0]) {
    if (config_override_set(x2::config::ConfigOverride::SaveDir, saves, 1) != 0)
      return JNI_FALSE;
  } else {
    config_override_unset(x2::config::ConfigOverride::SaveDir);
  }
  if (trace_files == JNI_TRUE) {
    if (config_override_set(x2::config::ConfigOverride::Files, "1", 1) != 0)
      return JNI_FALSE;
  } else {
    config_override_unset(x2::config::ConfigOverride::Files);
  }
  if (requested_boot_map[0]) {
    if (config_override_set(x2::config::ConfigOverride::BootMap,
                            requested_boot_map, 1) != 0)
      return JNI_FALSE;
  } else {
    config_override_unset(x2::config::ConfigOverride::BootMap);
  }
  /* The synthetic pad touch publishes through is attached by the touch owner
   * itself (src/input/touch_runtime.cpp), on every platform. Setting
   * X2_VIRTUAL_PAD here was the only reason Android's touch worked and no
   * other platform's did. */
  return JNI_TRUE;
}

/* The validated install directory, or null when the selection is refused. */
extern "C" JNIEXPORT jstring JNICALL
Java_com_someoneisworking_xmen2_XMen2SetupActivity_nativeValidateInstall(
    JNIEnv *environment, jclass, jstring source, jstring archive_destination,
    jobjectArray refusal) {
  char source_path[sizeof install_source];
  char destination[sizeof install_source];
  char directory[sizeof install_source];
  char reason[512];
  if (!read_string(environment, source, source_path, sizeof source_path) ||
      !read_string(environment, archive_destination, destination,
                   sizeof destination))
    return nullptr;
  if (!x2::native::install_picker_resolve_selection(
          source_path, destination[0] ? destination : nullptr, directory,
          sizeof directory, reason, sizeof reason)) {
    __android_log_print(ANDROID_LOG_WARN, "XMen2", "install rejected: %s",
                        reason);
    environment->SetObjectArrayElement(refusal, 0,
                                       environment->NewStringUTF(reason));
    return nullptr;
  }
  return environment->NewStringUTF(directory);
}

/* The game a computer left in the app's own folder `external`, as {directory,
 * saves, refusal}; directory is empty when there is none to play. */
extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_someoneisworking_xmen2_XMen2SetupActivity_nativeHandedGame(
    JNIEnv *environment, jclass, jstring external) {
  char folder[sizeof install_source];
  if (!read_string(environment, external, folder, sizeof folder))
    return nullptr;
  const x2::native::HandedGame game = x2::native::handed_game(folder);
  __android_log_print(ANDROID_LOG_INFO, "XMen2", "handed game: \"%s\" %s",
                      game.directory.c_str(), game.refusal.c_str());
  jobjectArray answer = environment->NewObjectArray(
      3, environment->FindClass("java/lang/String"), nullptr);
  const std::array<const std::string *, 3> parts = {&game.directory,
                                                    &game.saves, &game.refusal};
  for (jsize i = 0; i < 3; ++i)
    environment->SetObjectArrayElement(
        answer, i, environment->NewStringUTF(parts[(size_t)i]->c_str()));
  return answer;
}

/* Mounts the player's install folder and returns the path it appears at. */
extern "C" JNIEXPORT jstring JNICALL
Java_com_someoneisworking_xmen2_XMen2SetupActivity_nativeMountInstallFolder(
    JNIEnv *environment, jclass, jobject tree) {
  std::unique_ptr<x2::native::HostFileTree> backend =
      x2::native::android_document_tree_backend(environment, tree);
  if (!backend)
    return nullptr;
  x2::native::host_files_mount(x2::native::kAndroidDocumentTreeRoot,
                               std::move(backend));
  return environment->NewStringUTF(x2::native::kAndroidDocumentTreeRoot);
}

namespace {

std::thread *log_reader;

void logcat_reader(int descriptor) {
  std::array<char, 1024> bytes;
  std::string pending;
  for (;;) {
    const ssize_t count = ::read(descriptor, bytes.data(), bytes.size());
    if (count == 0)
      break;
    if (count < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    pending.append(bytes.data(), static_cast<size_t>(count));
    size_t newline;
    while ((newline = pending.find('\n')) != std::string::npos) {
      __android_log_write(ANDROID_LOG_INFO, "x2native",
                          pending.substr(0, newline).c_str());
      pending.erase(0, newline + 1);
    }
  }
  if (!pending.empty())
    __android_log_write(ANDROID_LOG_INFO, "x2native", pending.c_str());
  ::close(descriptor);
}

void stop_log_router() {
  ::fflush(nullptr);
  ::close(STDOUT_FILENO);
  ::close(STDERR_FILENO);
  if (log_reader && log_reader->joinable())
    log_reader->join();
}

} // namespace

namespace x2::native {

void android_log_stdio() {
  static bool routed = false;
  if (routed)
    return;
  int pipe_descriptors[2];
  if (::pipe(pipe_descriptors) != 0)
    return;
  if (::dup2(pipe_descriptors[1], STDOUT_FILENO) < 0 ||
      ::dup2(pipe_descriptors[1], STDERR_FILENO) < 0) {
    ::close(pipe_descriptors[0]);
    ::close(pipe_descriptors[1]);
    return;
  }
  ::close(pipe_descriptors[1]);
  /* The reader receives every completed write. On normal exit the atexit
   * hook flushes, closes, and joins it before process teardown. */
  log_reader = new std::thread(logcat_reader, pipe_descriptors[0]);
  ::setvbuf(stdout, nullptr, _IOLBF, 0);
  ::setvbuf(stderr, nullptr, _IONBF, 0);
  ::atexit(stop_log_router);
  routed = true;
}

const char *android_install_source() {
  return install_source[0] ? install_source : nullptr;
}

} // namespace x2::native

#else

namespace x2::native {

const char *android_install_source() { return nullptr; }

void android_log_stdio() {}

} // namespace x2::native

#endif
