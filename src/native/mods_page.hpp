#ifndef X2_MODS_PAGE_HPP
#define X2_MODS_PAGE_HPP

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
std::size_t mods_page_count();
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
/* The folder as openSU sees it, looked at again: it puts archives there and
   takes them away while the game runs. A new one is unpacked by the next
   passes of mods_page_service. */
struct ModInFolder {
  /* The archive's file name, or the mod's folder where there is none. */
  std::string id;
  bool on = true;
  /* Why it cannot be used, for the player. */
  std::string problem;
};
std::vector<ModInFolder> mods_in_folder();
/* False when there is no such mod. */
bool mods_turn(const std::string &id, bool on);
/* Another number once anything about the mods changed. From any thread. */
unsigned mods_page_changes();
/* Once a pass of the event pump. */
void mods_page_service();

} // namespace x2::native

#endif
