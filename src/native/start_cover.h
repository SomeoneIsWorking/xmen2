#pragma once

namespace x2::native {

/* Android's "Loading" over the empty window, from the tap that starts the app
 * to its first picture (XMen2GameActivity). Nothing on other systems, where a
 * window opens with its picture. From any thread. */
#ifdef __ANDROID__
void start_cover_show();
void start_cover_lift();
#else
inline void start_cover_show() {}
inline void start_cover_lift() {}
#endif

} // namespace x2::native
