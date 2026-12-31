#ifndef X2_MODS_PAGE_HPP
#define X2_MODS_PAGE_HPP

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

struct SDL_Window;

/* The Mods page of Options: adding a mod from a file or a folder, and each one
   on or off. All of it is for the thread that polls the host's events, but
   for the reading calls. */
namespace x2::native {

/* Whether this host has the page. */
bool mods_offered();

/* The mod in a row of the page, from 0; none past the last. */
struct ModRow {
  std::string name;
  /* The friend it was copied from; empty for one of the player's own. */
  std::string from;
  bool on = true;
};
std::optional<ModRow> mods_page_row(std::size_t index);
/* The text under the page's rows. */
std::string mods_page_text();

/* The player chose the row `key`, or stepped the mod at `index`. */
void mods_page_choose(std::string_view key, SDL_Window *window);
void mods_page_step(std::size_t index);
/* The player's answer in the file window: a mod's archive or folder. From any
   thread. */
void mods_page_add(const std::string &path);
/* The library was changed elsewhere. From any thread. */
void mods_page_refresh();
/* Once a pass of the event pump. */
void mods_page_service();

} // namespace x2::native

#endif
