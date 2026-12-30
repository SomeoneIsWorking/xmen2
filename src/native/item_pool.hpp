#ifndef X2_ITEM_POOL_HPP
#define X2_ITEM_POOL_HPP

#include <cstdint>

namespace x2::native {

/* Every item worn, carried, stored or lying in a level is one of these. The
   original has 256. */
inline constexpr std::uint32_t kItemPoolCapacity = 512u;
/* What each of them does beyond its kind. The original has 375. */
inline constexpr std::uint32_t kItemEffectPoolCapacity = 1024u;

} // namespace x2::native

#endif
