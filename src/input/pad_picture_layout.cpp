#include "pad_picture_layout.hpp"

#include <algorithm>
#include <array>

namespace x2::input {
namespace {

/* The body's 72-unit cell (port-assets devices/gamepad_body), y down; the
   picture is its rows from kTop to kBottom, the shoulders over the body. */
constexpr float kCell = 72.0F;
constexpr float kTop = 8.0F;
constexpr float kBottom = 68.0F;
static_assert(kPadPictureAspect == (kBottom - kTop) / kCell);

/* A part's middle and size in that cell. */
struct Place {
  std::uint32_t code;
  /* The codes this part stands for, a stick's directions among them. */
  std::uint32_t first;
  std::uint32_t last;
  float x;
  float y;
  float size;
};

constexpr std::array<Place, 13> kPlaces{{
    {0x05u, 0x05u, 0x05u, 10.0F, 13.0F, 10.0F},           /* LT */
    {0x19u, 0x19u, 0x19u, 22.0F, 13.0F, 10.0F},           /* LB */
    {0x1au, 0x1au, 0x1au, 50.0F, 13.0F, 10.0F},           /* RB */
    {0x06u, 0x06u, 0x06u, 62.0F, 13.0F, 10.0F},           /* RT */
    {0x1du, 0x01u, 0x04u, 17.0F, 32.0F, 13.0F},           /* Left stick */
    {kPadPictureDpad, 0x11u, 0x14u, 28.0F, 45.5F, 12.0F}, /* D-pad */
    {0x1eu, 0x07u, 0x0au, 43.0F, 45.5F, 12.0F},           /* Right stick */
    {0x1bu, 0x1bu, 0x1bu, 31.0F, 31.0F, 6.5F},            /* Back */
    {0x1cu, 0x1cu, 0x1cu, 40.0F, 31.0F, 6.5F},            /* Start */
    {0x15u, 0x15u, 0x15u, 55.0F, 39.8F, 7.6F},            /* A */
    {0x16u, 0x16u, 0x16u, 62.8F, 33.0F, 7.6F},            /* B */
    {0x17u, 0x17u, 0x17u, 47.2F, 33.0F, 7.6F},            /* X */
    {0x18u, 0x18u, 0x18u, 55.0F, 26.2F, 7.6F},            /* Y */
}};

} // namespace

SceneBox pad_picture_body(const SceneBox &area) {
  const float unit = area.width() / kCell;
  return {area.left, area.top - (kCell - kTop) * unit, area.right,
          area.top + kTop * unit};
}

std::vector<PadPicturePart> layout_pad_picture(const SceneBox &area,
                                               std::uint32_t lit) {
  std::vector<PadPicturePart> out;
  if (!(area.width() > 0.0F) || !(area.height() > 0.0F)) {
    return out;
  }
  const float unit = area.width() / kCell;
  for (const Place &place : kPlaces) {
    const bool on = lit != 0u && (lit == place.code ||
                                  (lit >= place.first && lit <= place.last));
    const float half = 0.5F * place.size * unit;
    const float x = area.left + place.x * unit;
    const float z = area.top - (place.y - kTop) * unit;
    out.push_back(
        {on ? lit : place.code, {x - half, z - half, x + half, z + half}, on});
  }
  return out;
}

} // namespace x2::input
