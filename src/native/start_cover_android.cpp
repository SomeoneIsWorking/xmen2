#include "start_cover.h"

#if defined(__ANDROID__)
#include "android_java_call.hpp"

namespace x2::native {

void start_cover_show() {
  JavaCall().run(JavaCall::activity(), "showCover", "()V");
}

void start_cover_lift() {
  JavaCall().run(JavaCall::activity(), "liftCover", "()V");
}

} // namespace x2::native
#endif
