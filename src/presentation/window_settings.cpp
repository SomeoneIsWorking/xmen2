#include "window_settings.h"

#include "display_geometry.h"

#include <SDL3/SDL.h>
#include <stdio.h>

static int g_owns_geometry;

static int fail(char *why, int whyn, const char *operation) {
  if (why && whyn > 0)
    snprintf(why, (size_t)whyn, "%s failed: %s", operation, SDL_GetError());
  return 0;
}

/* A size in pixels as the points SDL sizes a window in. */
static int points(unsigned pixels, float density) {
  return (int)((float)pixels / density + 0.5f);
}

/* Whether `window` is a framed window with exactly the settings' pixels. */
static bool is_window_of(SDL_Window *window,
                         const x2::config::Settings *settings) {
  unsigned width = 0, height = 0;
  const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
  return !(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS)) &&
         x2::presentation::window_pixel_size(window, &width, &height) &&
         width == settings->width && height == settings->height;
}

static int set_exclusive_mode(SDL_Window *window, unsigned width,
                              unsigned height) {
  SDL_DisplayMode **modes;
  const SDL_DisplayMode *best = NULL;
  SDL_DisplayID display = SDL_GetDisplayForWindow(window);
  int count = 0, i;

  modes = SDL_GetFullscreenDisplayModes(display, &count);
  int applied;
  if (!modes)
    return 0;
  for (i = 0; i < count; i++)
    if ((unsigned)modes[i]->w == width && (unsigned)modes[i]->h == height &&
        (!best || modes[i]->refresh_rate > best->refresh_rate))
      best = modes[i];
  applied = best && SDL_SetWindowFullscreenMode(window, best);
  SDL_free(modes);
  return applied;
}

namespace x2::presentation {

int window_settings_apply(SDL_Window *window,
                          const x2::config::Settings *settings, char *why,
                          int whyn) {
  if (!window || !settings) {
    if (why && whyn > 0)
      snprintf(why, (size_t)whyn, "window and settings are required");
    return 0;
  }
  if (host_window_fills_display()) {
    g_owns_geometry = 1;
    if (why && whyn > 0)
      snprintf(why, (size_t)whyn, "the host's window fills the display");
    return 1;
  }
  if (settings->window_mode == x2::config::WindowMode::Windowed) {
    /* A window the player sized is where it should be already; placing it
       again would pull it out from under the pointer. */
    if (g_owns_geometry && is_window_of(window, settings)) {
      if (why && whyn > 0)
        snprintf(why, (size_t)whyn, "the window has that size");
      return 1;
    }
    if (!SDL_SetWindowFullscreen(window, false))
      return fail(why, whyn, "leaving fullscreen");
    if (!SDL_SetWindowFullscreenMode(window, NULL))
      return fail(why, whyn, "clearing the exclusive display mode");
    if (!SDL_SetWindowBordered(window, true) ||
        !SDL_SetWindowResizable(window, true))
      return fail(why, whyn, "restoring the window frame");
    float density = SDL_GetWindowPixelDensity(window);
    if (!(density > 0.0f))
      density = 1.0f;
    SDL_SetWindowMinimumSize(window, points(x2::config::kMinWidth, density),
                             points(x2::config::kMinHeight, density));
    if (!window_set_pixels(window, settings->width, settings->height))
      return fail(why, whyn, "setting the windowed resolution");
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED,
                          SDL_WINDOWPOS_CENTERED);
  } else if (settings->window_mode == x2::config::WindowMode::Borderless) {
    if (!SDL_SetWindowFullscreenMode(window, NULL))
      return fail(why, whyn, "selecting desktop fullscreen");
    if (!SDL_SetWindowBordered(window, false) ||
        !SDL_SetWindowResizable(window, false) ||
        !SDL_SetWindowFullscreen(window, true))
      return fail(why, whyn, "entering borderless fullscreen");
  } else if (settings->window_mode == x2::config::WindowMode::Fullscreen) {
    if (!set_exclusive_mode(window, settings->width, settings->height)) {
      if (why && whyn > 0)
        snprintf(why, (size_t)whyn, "display has no %ux%u exclusive mode",
                 settings->width, settings->height);
      return 0;
    }
    if (!SDL_SetWindowBordered(window, false) ||
        !SDL_SetWindowResizable(window, false) ||
        !SDL_SetWindowFullscreen(window, true))
      return fail(why, whyn, "entering exclusive fullscreen");
  } else {
    if (why && whyn > 0)
      snprintf(why, (size_t)whyn, "unknown window mode %d",
               (int)settings->window_mode);
    return 0;
  }
  if (!SDL_SyncWindow(window))
    return fail(why, whyn, "synchronising window");
  g_owns_geometry = 1;
  if (why && whyn > 0)
    snprintf(why, (size_t)whyn, "%s %ux%u",
             window_mode_name(settings->window_mode), settings->width,
             settings->height);
  return 1;
}

bool window_set_pixels(SDL_Window *window, unsigned width, unsigned height) {
  float density = SDL_GetWindowPixelDensity(window);
  if (!(density > 0.0f))
    density = 1.0f;
  return SDL_SetWindowSize(window, points(width, density),
                           points(height, density));
}

int window_settings_owns_geometry() {
  return g_owns_geometry || host_window_fills_display();
}

} // namespace x2::presentation
