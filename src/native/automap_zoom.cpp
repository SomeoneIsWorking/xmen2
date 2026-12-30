/* automap_zoom.hpp has the contract. */
#include "automap_zoom.hpp"

#include "automap_touch.hpp"
#include "guest_memory.h"
#include "x86rt.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <cmath>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;

/* Farther, the map's cells in reach grow with the square of it. */
constexpr float kFarthest = 0.5F;
constexpr float kNearest = 3.0F;

} // namespace

void AutomapZoom::opened() {
  scale_ = automap_scale();
  cells_ = RD32(exe::g_AutoMapCells);
  zoom_ = 1.0F;
}

presentation::ScenePoint AutomapZoom::middle() {
  return {static_cast<float>(RDF32(exe::g_AutoMapCentreX)),
          static_cast<float>(RDF32(exe::g_AutoMapCentreZ))};
}

void AutomapZoom::by(std::uint32_t menu, float times,
                     presentation::ScenePoint point) {
  const float next = std::clamp(zoom_ * times, kFarthest, kNearest);
  if (next == zoom_ || !(scale_ > 0.0F)) {
    return;
  }
  const presentation::ScenePoint centre = middle();
  automap_look_at(
      menu, input::automap_zoomed(automap_view(menu),
                                  {point.x - centre.x, point.z - centre.z},
                                  scale_ * zoom_, scale_ * next));
  zoom_ = next;
  WRF32(exe::g_AutoMapScale, scale_ * zoom_);
  /* The game draws the cells this near the middle. */
  WR32(exe::g_AutoMapCells,
       static_cast<std::uint32_t>(
           std::ceil(static_cast<float>(cells_) / std::min(zoom_, 1.0F))));
}

} // namespace x2::native
