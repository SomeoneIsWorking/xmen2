#ifndef X2_AUTOMAP_ZOOM_HPP
#define X2_AUTOMAP_ZOOM_HPP

#include "../presentation/retail_scene_plane.hpp"

#include <cstdint>

/* The automap screen's zoom, which the game does not have: a share of the map
   scale the game sets when the screen opens. Guest thread. */
namespace x2::native {

class AutomapZoom {
public:
  /* The screen has opened: the game has just set its own scale. */
  void opened();
  /* `times` nearer (above 1) or farther, the ground at `point` of the scene
     staying where it is; `menu` is the CMenuAutoMap. */
  void by(std::uint32_t menu, float times, presentation::ScenePoint point);
  /* The middle of the map in the scene. */
  static presentation::ScenePoint middle();
  float zoom() const { return zoom_; }

private:
  float scale_ = 0.0F;
  std::uint32_t cells_ = 0;
  float zoom_ = 1.0F;
};

} // namespace x2::native

#endif
