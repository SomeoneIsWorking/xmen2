#pragma once

#include <optional>

namespace x2::native {

/* The "Loading" bar's owner. A load holds the game's thread, so nothing is
 * drawn while it runs; this counts the files it opens and presents the last
 * picture again now and then, with the bar over it (src/ui/loading_document).
 *
 * The first load is the game's own start, from its first picture to the
 * first level, unless the start plays the introduction. */
void load_screen_start_begin(const char *config_directory);
void load_screen_frame_presented(void);
void load_screen_level_begin(const char *map);
void load_screen_level_end(void);
/* The game opened a file; the picture may be presented from here. */
void load_screen_file_opened(void);

/* 0 to 1 while a bar is wanted. */
std::optional<float> load_screen_progress(void);

} // namespace x2::native
