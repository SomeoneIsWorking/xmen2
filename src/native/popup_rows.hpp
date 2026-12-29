#ifndef X2_POPUP_ROWS_HPP
#define X2_POPUP_ROWS_HPP

#include "x86rt.h"

#include <cstdint>

/* The game's own draw and pointer of CPopupDialog with room between its
   entries (popup_row_spacing.hpp). */
namespace x2::native {

void popup_rows_draw(CPU *cpu);
void popup_rows_pointer(CPU *cpu);

} // namespace x2::native

#endif
