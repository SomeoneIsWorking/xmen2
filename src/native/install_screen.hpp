#pragma once

#include <string>

namespace x2::native {

/* On Android the folder the player picked is remembered by the system's grant
 * to it, and brings its own saves; the screen looks there before it opens. */
#if defined(__ANDROID__)
inline constexpr bool kInstallScreenRemembers = true;
#else
inline constexpr bool kInstallScreenRemembers = false;
#endif

/* The first-run screen: shared setup-ui in X-Men's look, in a window of its
 * own. Returns the installation the player chose, or nothing when they left. */
std::string install_screen_ask();

} // namespace x2::native
