/*
 * Native prompt art at the exact Alchemy text-batch boundary.
 *
 * The live D3D callsite probe separated two draws made while prompt quads were
 * pending: the 57-primitive draw returns into drawIndexed at 0x10035666, while
 * the stock text plane returns into drawNonIndexed at 0x10035489. Ghidra names
 * the owner Gap::Gfx::igDxVisualContext::drawNonIndexed at libIGGfx
 * 0x100352d0. That body calls updateContextState at 0x10034e60 and then
 * submits to D3D. The override brackets the semantic non-indexed batch; while
 * prompt quads are pending, the batch's first draw has the SVG drawn in front
 * of it, with the now-final world/view/projection matrices, and the ordinary
 * text follows around the prompts.
 */
#include "prompt_glyph_batch.h"
#include "guest_memory.h"
#include "x2_log.h"

#include "d3d8_before_draw.h"
#include "gpu_prompt_glyphs.h"
#include "prompt_glyph_quads.h"
#include "ui_transform.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <array>
#include <stdio.h>

namespace x2::native {

/* The batch being drawn: igDxVisualContext::drawNonIndexed's context and
   arguments. */
static uint32_t g_context, g_primitives, g_start;
static unsigned long g_calls, g_with_pending, g_with_prompts, g_drawn;
static unsigned long g_transform_refused, g_gpu_refused;
static unsigned long g_unreadable_count, g_unreadable_array;
static std::array<PromptQuad, kPromptQuadsMax> g_taken;

/*
 * The batch's draw is about to be submitted, so its transform is final. A text
 * pass lays all of its strings out before it draws any, so what is pending here
 * may belong to later draws: this draw takes only the quads whose collapsed
 * glyphs lie in the vertex range it submits -- the context's current vertex
 * array at VC+0x1f0, a strip of primitiveCount + 2 vertices from startVertex --
 * and the rest wait for their own draws (issue #184).
 */
static void draw_prompts_of_the_batch() {
  float mvp[16];
  uint32_t vertex_array;
  if (!guest_memory_try_read32(g_context + 0x1f0u, &vertex_array)) {
    g_unreadable_array++;
    return;
  }
  const unsigned count = prompt_quads_take_range(
      vertex_array, g_start, g_primitives + 2u, g_taken.data());
  if (!count)
    return;
  g_with_prompts++;
  if (!ui_transform_current(g_context, mvp))
    g_transform_refused += count;
  else if (!x2::gpu::gpu_prompt_glyphs_render(g_taken.data(), count, mvp))
    g_gpu_refused += count;
  else
    g_drawn += count;
}

void prompt_glyph_batch_draw_nonindexed(CPU *C) {
  g_calls++;
  if (prompt_quads_pending()) {
    g_with_pending++;
    g_context = C->reg[kX86pEcx];
    /* drawNonIndexed(type, primitiveCount, startVertex), RET 0xc. CHECKED,
       not dereferenced: these decide which retained prompt a draw places, and
       a draw whose arguments cannot be read places none rather than placing
       the wrong one. */
    if (guest_memory_try_read32(C->reg[kX86pEsp] + 8u, &g_primitives) &&
        guest_memory_try_read32(C->reg[kX86pEsp] + 0xcu, &g_start))
      x2::d3d8::g_before_next_draw = draw_prompts_of_the_batch;
    else
      g_unreadable_count++;
  }
  x86_guest_body(C, "libIGGfx.dll", 0x100352d0u);
  /* A batch that submitted nothing places nothing in a later one's draw. */
  x2::d3d8::g_before_next_draw = nullptr;
}

__attribute__((constructor)) static void x2_prompt_glyph_batch_register(void) {
  x86_register_override("libIGGfx.dll", 0x100352d0u,
                        prompt_glyph_batch_draw_nonindexed);
}

void prompt_glyph_batch_report(void) {
  x2_log_info("  Alchemy non-indexed text boundary: %lu draw call(s), %lu "
              "with prompt quads pending; %lu carried prompt quads; %lu glyph "
              "quad(s) submitted, %lu refused because the matching engine "
              "transform was unavailable, %lu refused by the GPU path\n",
              g_calls, g_with_pending, g_with_prompts, g_drawn,
              g_transform_refused, g_gpu_refused);
  if (g_unreadable_count)
    x2_log_info("        %lu draw(s) had an unreadable primitive count or "
                "start vertex -- no retained prompt could be attributed to "
                "them\n",
                g_unreadable_count);
  if (g_unreadable_array)
    x2_log_info("        %lu draw(s) had no readable vertex array at "
                "VC+0x1f0 -- their prompts stayed undrawn\n",
                g_unreadable_array);
  if (!g_calls)
    x2_log_info("        ZERO calls at libIGGfx.dll 0x100352d0 -- the "
                "engine's non-indexed draw boundary was not reached.\n");
}

} // namespace x2::native
