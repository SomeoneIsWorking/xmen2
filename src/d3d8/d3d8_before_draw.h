/*
 * d3d8_before_draw.h -- work to put in front of the next draw the guest makes.
 *
 * Whoever sets it wants its own pixels under that one draw. It runs once, when
 * the draw's request arrives and its transforms are final, and it may run no
 * guest code: a draw is a leaf (override_leaf.h).
 */
#ifndef X2_D3D8_BEFORE_DRAW_H
#define X2_D3D8_BEFORE_DRAW_H

namespace x2::d3d8 {

inline void (*g_before_next_draw)();

inline void run_before_next_draw() {
  if (void (*const work)() = g_before_next_draw) {
    g_before_next_draw = nullptr;
    work();
  }
}

} // namespace x2::d3d8

#endif
