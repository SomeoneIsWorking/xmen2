#pragma once

#include "x2_log.h"

#include <SDL3/SDL_system.h>
#include <jni.h>

#include <string>

namespace x2::native {

/* One call into Java and the references it makes. SDL attaches the calling
 * thread, which may be any. */
class JavaCall {
public:
  static jobject activity() {
    return static_cast<jobject>(SDL_GetAndroidActivity());
  }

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
    x2_log_error("android: the activity's %s failed.\n", name);
    env_->ExceptionDescribe();
    env_->ExceptionClear();
    return true;
  }

  JNIEnv *env_;
  bool framed_;
};

} // namespace x2::native
