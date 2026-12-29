#include "install_device_android.hpp"

#if defined(__ANDROID__)
#include "android_document_tree.h"
#include "handed_game.hpp"
#include "host_files.h"
#include "install_picker.h"
#include "x2_log.h"

#include <SDL3/SDL_system.h>

#include <array>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#include <utility>

namespace x2::native {

namespace {

constexpr const char *kGame = "/game";
constexpr const char *kSaves = "/saves";

/* One call into Java and the references it makes. SDL attaches the calling
 * thread, which may be any. */
class JavaCall {
public:
  JavaCall()
      : env_(static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv())),
        framed_(env_ && env_->PushLocalFrame(kReferences) == 0) {}
  ~JavaCall() {
    if (framed_)
      env_->PopLocalFrame(nullptr);
  }
  JavaCall(const JavaCall &) = delete;
  JavaCall &operator=(const JavaCall &) = delete;
  JavaCall(JavaCall &&) = delete;
  JavaCall &operator=(JavaCall &&) = delete;

  JNIEnv *env() const { return framed_ ? env_ : nullptr; }

  template <typename... Arguments>
  jobject object(jobject on, const char *name, const char *signature,
                 Arguments... arguments) {
    const jmethodID method = found(on, name, signature);
    if (!method)
      return nullptr;
    jobject result = env_->CallObjectMethod(on, method, arguments...);
    return threw(name) ? nullptr : result;
  }

  template <typename... Arguments>
  void run(jobject on, const char *name, const char *signature,
           Arguments... arguments) {
    if (const jmethodID method = found(on, name, signature)) {
      env_->CallVoidMethod(on, method, arguments...);
      threw(name);
    }
  }

  std::string text(jobject value) {
    if (!value)
      return {};
    auto *string = static_cast<jstring>(value);
    const char *utf = env_->GetStringUTFChars(string, nullptr);
    std::string copy = utf ? utf : "";
    if (utf)
      env_->ReleaseStringUTFChars(string, utf);
    return copy;
  }

private:
  static constexpr jint kReferences = 16;

  jmethodID found(jobject on, const char *name, const char *signature) {
    if (!framed_ || !on)
      return nullptr;
    const jmethodID method =
        env_->GetMethodID(env_->GetObjectClass(on), name, signature);
    return threw(name) ? nullptr : method;
  }

  bool threw(const char *name) {
    if (!env_->ExceptionCheck())
      return false;
    x2_log_error("install setup: the activity's %s failed.\n", name);
    env_->ExceptionDescribe();
    env_->ExceptionClear();
    return true;
  }

  JNIEnv *env_;
  bool framed_;
};

/* Whether `executable` can be played; fills `found` with it or the reason. */
bool judge(const std::string &executable, InstallDevice::Found &found) {
  std::array<char, 4096> directory{};
  std::array<char, 512> reason{};
  if (!install_picker_resolve_selection(executable.c_str(), nullptr,
                                        directory.data(), directory.size(),
                                        reason.data(), reason.size())) {
    found.refusal = reason.data();
    return false;
  }
  found.directory = directory.data();
  found.refusal.clear();
  return true;
}

InstallDevice::Event event_named(std::string_view name) {
  if (name == "folder")
    return InstallDevice::Event::FolderPicked;
  if (name == "archive")
    return InstallDevice::Event::ArchiveCopied;
  if (name == "placed")
    return InstallDevice::Event::GamePlaced;
  if (name == "failed")
    return InstallDevice::Event::Failed;
  return InstallDevice::Event::NothingPicked;
}

} // namespace

AndroidInstallDevice::AndroidInstallDevice() {
  JavaCall java;
  if (!java.env())
    return;
  jobject setup =
      java.object(static_cast<jobject>(SDL_GetAndroidActivity()),
                  "installSetup",
                  "()Lcom/someoneisworking/xmen2/XMen2InstallSetup;");
  if (setup)
    setup_ = java.env()->NewGlobalRef(setup);
}

AndroidInstallDevice::~AndroidInstallDevice() {
  const JavaCall java;
  if (java.env() && setup_)
    java.env()->DeleteGlobalRef(setup_);
}

void AndroidInstallDevice::call(const char *method) const {
  JavaCall().run(setup_, method, "()V");
}

InstallDevice::Found AndroidInstallDevice::find() {
  JavaCall java;
  Found found;
  const std::string debug =
      java.text(java.object(setup_, "debugInstall", "()Ljava/lang/String;"));
  if (!debug.empty() && judge(debug, found))
    return found;

  jobject tree = java.object(
      setup_, "folder",
      "()Lio/github/someoneisworking/android/AndroidDocumentTree;");
  if (tree) {
    found.folder = true;
    std::unique_ptr<HostFileTree> files =
        android_document_tree_backend(java.env(), tree);
    if (!files) {
      found.refusal = "The folder could not be opened.";
      return found;
    }
    host_files_mount(kAndroidDocumentTreeRoot, std::move(files));
    const std::string root = kAndroidDocumentTreeRoot;
    const std::string executable = root + kGame + "/XMen2.exe";
    struct stat info{};
    if (host_stat(executable.c_str(), &info) == 0 &&
        judge(executable, found)) {
      found.saves = root + kSaves;
      call("discardRetiredInstall");
      return found;
    }
  }

  const std::string external =
      java.text(java.object(setup_, "externalFiles", "()Ljava/lang/String;"));
  if (external.empty())
    return found;
  const HandedGame handed = handed_game(external);
  if (!handed.directory.empty()) {
    found.directory = handed.directory;
    found.saves = handed.saves;
    found.refusal.clear();
  } else if (found.refusal.empty() && !handed.refusal.empty()) {
    found.refusal =
        "The game that a computer put here cannot be used. " + handed.refusal;
  }
  return found;
}

void AndroidInstallDevice::pick_folder() { call("pickFolder"); }

void AndroidInstallDevice::pick_archive() { call("pickArchive"); }

void AndroidInstallDevice::discard_copies() { call("discardCopies"); }

void AndroidInstallDevice::place_game(const std::string &directory) {
  JavaCall java;
  if (java.env())
    java.run(setup_, "placeGame", "(Ljava/lang/String;)V",
             java.env()->NewStringUTF(directory.c_str()));
}

std::optional<InstallDevice::Happened> AndroidInstallDevice::next_event() {
  JavaCall java;
  auto *parts = static_cast<jobjectArray>(
      java.object(setup_, "takeEvent", "()[Ljava/lang/String;"));
  if (!parts)
    return std::nullopt;
  const jsize count = java.env()->GetArrayLength(parts);
  const auto part = [&](jsize index) {
    return index < count
               ? java.text(java.env()->GetObjectArrayElement(parts, index))
               : std::string{};
  };
  return Happened{event_named(part(0)), part(1), part(2)};
}

InstallDevice::Copy AndroidInstallDevice::copy() {
  JavaCall java;
  auto *state =
      static_cast<jlongArray>(java.object(setup_, "copyState", "()[J"));
  std::array<jlong, 3> values{};
  if (state)
    java.env()->GetLongArrayRegion(state, 0, values.size(), values.data());
  return {.active = values[0] != 0,
          .copied = static_cast<std::uint64_t>(values[1]),
          .total = static_cast<std::uint64_t>(values[2])};
}

void AndroidInstallDevice::notify(const std::string &text, std::uint64_t copied,
                                  std::uint64_t total) {
  JavaCall java;
  if (java.env())
    java.run(setup_, "notifyProgress", "(Ljava/lang/String;JJ)V",
             java.env()->NewStringUTF(text.c_str()),
             static_cast<jlong>(copied), static_cast<jlong>(total));
}

} // namespace x2::native
#endif
