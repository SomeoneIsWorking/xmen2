#include "mods_page.hpp"

/* A browser page has no file window and no folder of the player's. */
namespace x2::native {

bool mods_offered() { return false; }
std::optional<ModRow> mods_page_row(std::size_t) { return std::nullopt; }
std::size_t mods_page_count() { return 0u; }
std::string mods_page_text() { return {}; }
void mods_page_choose(std::string_view, SDL_Window *) {}
void mods_page_step(std::size_t) {}
void mods_page_add(const std::string &) {}
void mods_page_service() {}

} // namespace x2::native
