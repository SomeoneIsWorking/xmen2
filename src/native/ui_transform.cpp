/*
 * Native ownership of Alchemy's converted matrix state.
 *
 * libIGGfx!igDxVisualContext::setMatrix retains engine matrices, then calls
 * computeMatrix_Dx before IDirect3DDevice8::SetTransform. The internal stack
 * mapping is evidenced by DAT_100cfc60: projection 0 -> D3DTS_PROJECTION,
 * modelview 1 -> D3DTS_WORLD, and converted view 14 -> D3DTS_VIEW.
 * Mirroring the three outputs here keeps prompt vertices in the exact stock
 * (x,0,y) text plane without reconstructing intent from D3D state.
 */
#include "ui_transform.h"
#include "guest_memory.h"
#include "kept_state.h"
#include "x2_log.h"

#include "gpu_matrix.h"
#include "libiggfx_symbols.hpp"
#include "override_leaf.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "guest_body.h"
#include <stdio.h>
#include <string.h>

namespace x2::native {

namespace iggfx = x2::symbols::libiggfx;
#define LIBIGGFX_PREFERRED_BASE 0x10000000u

enum { UI_PROJECTION = 0, UI_WORLD = 1, UI_VIEW = 14 };

static float g_projection[16], g_world[16], g_view[16];
static uint32_t g_context;
static int g_have_context;
static unsigned g_valid;
X2_KEEP(g_projection, g_world, g_view, g_context, g_have_context, g_valid);
static unsigned long g_calls, g_context_selections, g_captured, g_unreadable;
static unsigned long g_published, g_context_refused;

static int read_matrix(uint32_t guest, float out[16]) {
  return guest_memory_try_read(guest, out, 16u * sizeof out[0]);
}

static unsigned selector_bit(uint32_t which) {
  if (which == UI_PROJECTION)
    return 1u;
  if (which == UI_WORLD)
    return 2u;
  if (which == UI_VIEW)
    return 4u;
  return 0u;
}

static void select_context(uint32_t context) {
  if (g_have_context && g_context == context)
    return;
  g_context = context;
  g_have_context = 1;
  g_valid = 0;
  g_context_selections++;
}

/*
 * The world matrix, selector 1, which the engine sets for nearly every draw:
 * computeMatrix_Dx(which, &output, input, &scale) answers it, and 10 to 13,
 * with the input's own address, RET 0x10. The others convert, and are left to
 * the body, as is the first call of all, which makes the constant matrix.
 */
static int world_matrix_leaf(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t which = RD32(esp + 4u);
  if (which != UI_WORLD && (which < 10u || which > 13u))
    return 0;
  static uint32_t s_ready;
  if (!s_ready)
    s_ready = x86_module_base("libIGGfx.dll") +
              (iggfx::g_ComputeMatrixReady - LIBIGGFX_PREFERRED_BASE);
  const uint32_t ready = RD8(s_ready);
  if (!(ready & 1u))
    return 0;
  const uint32_t output_ref = RD32(esp + 8u);
  const uint32_t input = RD32(esp + 0xcu);
  const uint32_t context = C->reg[kX86pEcx];
  if (which == UI_WORLD && !guest_memory_is_readable(input, sizeof g_world))
    return 0;
  g_calls++;
  select_context(context);
  if (which == UI_WORLD) {
    guest_memory_read(input, g_world, sizeof g_world);
    g_valid |= selector_bit(which);
    g_captured++;
  }
  WR32(output_ref, input);
  C->reg[kX86pEax] = output_ref;
  C->reg[kX86pEcx] = (context & ~0xffu) | ready;
  C->reg[kX86pEdx] = input;
  C->reg[kX86pEsp] = esp + 0x14u;
  return 1;
}

void ui_transform_compute_matrix(CPU *C) {
  if (world_matrix_leaf(C))
    return;
  uint32_t context = C->reg[kX86pEcx];
  uint32_t which = RD32(C->reg[kX86pEsp] + 4u);
  uint32_t output_ref = RD32(C->reg[kX86pEsp] + 8u);
  uint32_t output;
  float matrix[16];
  unsigned bit = selector_bit(which);

  g_calls++;
  /* Context and selector invalidation happen before the original body. If
     its output pointer is unreadable afterwards, no matrix retained from a
     prior call can still make this set appear complete. */
  select_context(context);
  g_valid &= ~bit;
  x86_guest_body(C, "libIGGfx.dll", iggfx::igDxVisualContext_computeMatrix);
  if (!bit)
    return;
  if (!guest_memory_try_read32(output_ref, &output) ||
      !read_matrix(output, matrix)) {
    g_unreadable++;
    return;
  }
  if (which == UI_PROJECTION) {
    memcpy(g_projection, matrix, sizeof matrix);
    bit = 1u;
  } else if (which == UI_WORLD) {
    memcpy(g_world, matrix, sizeof matrix);
    bit = 2u;
  } else {
    memcpy(g_view, matrix, sizeof matrix);
    bit = 4u;
  }
  g_valid |= bit;
  g_captured++;
}

__attribute__((constructor)) static void x2_ui_transform_register(void) {
  x86_register_override_leaf("libIGGfx.dll",
                             iggfx::igDxVisualContext_computeMatrix,
                             world_matrix_leaf);
  x86_register_override("libIGGfx.dll", iggfx::igDxVisualContext_computeMatrix,
                        ui_transform_compute_matrix);
}

int ui_transform_current(uint32_t context, float mvp[16]) {
  float world_view[16];
  if (!mvp)
    return 0;
  if (!g_have_context || context != g_context) {
    g_context_refused++;
    return 0;
  }
  if (g_valid != 7u)
    return 0;
  x2::gpu::gpu_matrix_multiply(g_world, g_view, world_view);
  x2::gpu::gpu_matrix_multiply(world_view, g_projection, mvp);
  g_published++;
  return 1;
}

int ui_transform_camera(float view_projection[16]) {
  const unsigned both = selector_bit(UI_VIEW) | selector_bit(UI_PROJECTION);
  if ((g_valid & both) != both)
    return 0;
  x2::gpu::gpu_matrix_multiply(g_view, g_projection, view_projection);
  return 1;
}

void ui_transform_report(void) {
  x2_log_info("  Engine UI transform: %lu computeMatrix_Dx call(s), %lu "
              "visual-context cache selection(s), %lu "
              "world/view/projection capture(s), %lu "
              "unreadable; %lu complete MVP snapshot(s) published and %lu "
              "cross-context request(s) refused\n",
              g_calls, g_context_selections, g_captured, g_unreadable,
              g_published, g_context_refused);
  if (g_valid != 7u)
    x2_log_info("        incomplete matrix set (projection=%d world=%d view=%d)"
                " -- native text-plane placement is refused\n",
                !!(g_valid & 1u), !!(g_valid & 2u), !!(g_valid & 4u));
}

} // namespace x2::native
