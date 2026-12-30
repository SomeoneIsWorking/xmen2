#include "no_graphics.h"

#include "win32_sdl.h"

#include <cstdlib>

void no_graphics_quit() {
#ifdef __APPLE__
  const char *text = "X-Men Legends II needs a Mac with Metal, and none was "
                     "found.";
#else
  const char *text =
      "X-Men Legends II needs a graphics card and a driver with Vulkan, and "
      "none was found.\n\n"
      "Installing the newest driver from the maker of the graphics card adds "
      "Vulkan on most cards made since 2012.";
#endif
  const char *const labels[] = {"Quit"};
  const int ids[] = {0};
  win32_sdl_dialog("X-Men Legends II", text, labels, ids, 1, 0);
  exit(1);
}
