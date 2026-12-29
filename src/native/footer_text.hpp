#ifndef X2_FOOTER_TEXT_HPP
#define X2_FOOTER_TEXT_HPP

#include "x86rt.h"

#include <cstdint>

/* A menu's button prompts, the lines with a $MENU_ token in its bottom bar. */
namespace x2::native {

/* CMenuItemText's draw of `self`; a prompt is drawn larger and lit. */
void footer_text_draw(CPU *cpu, std::uint32_t self);

} // namespace x2::native

#endif
