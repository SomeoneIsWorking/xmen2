#ifndef X2_MAP_MEMORY_HPP
#define X2_MAP_MEMORY_HPP

#include <cstdint>

namespace x2::native {

/* Around MapManager_ReadSave: where the save's `stream` stands before it, and,
   once it is through, the maps kept beside that save. */
std::uint32_t map_memory_save_begins(std::uint32_t stream);
void map_memory_save_read(std::uint32_t stream, std::uint32_t from);

} // namespace x2::native

#endif
