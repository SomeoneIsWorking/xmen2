#pragma once

namespace x2::native {

/* Route stdout/stderr to logcat. Android discards a process's stdio, so every
 * refusal the port prints on its way to exit() is otherwise invisible and a
 * deliberate exit is indistinguishable from a crash. No-op off Android. */
void android_log_stdio();

} // namespace x2::native
