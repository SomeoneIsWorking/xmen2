/*
 * automap_mesh.hpp -- the vertices of the game's map (CHudAutoMap,
 * XMen2.exe 0x0059fa70), built from the level's map strips.
 *
 * The map is built again every frame it is on, about the hero: each strip of
 * the cells in reach is moved, scaled, faded towards the rim and coloured by
 * whether the player has been there. The arithmetic is the guest's, in its
 * x87 order and 32-bit spills (x87_exact.h).
 *
 * external/xmen2-decomp/docs/notes/hud.md "Minimap" has the guest's side. The
 * layouts are the guest's own bytes, read in place.
 */
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace x2::native {

constexpr float kAutoMapCellUnits = 240.0f; /* 0x0069ddf4 */
constexpr float kAutoMapPerUnit = 1.0f / 240.0f;
constexpr int32_t kAutoMapCellsPerSide = 41;

struct AutoMapVertex {
  int16_t x, y;
  uint32_t colour; /* ARGB */
};
static_assert(sizeof(AutoMapVertex) == 8);

/* What the player has seen, a bit per 120 world units; set is unseen. */
struct AutoMapFog {
  uint32_t vtable;
  uint32_t unseen[211];
  int16_t origin_x, origin_y;
};
static_assert(offsetof(AutoMapFog, origin_x) == 0x350);

bool automap_unseen(const AutoMapFog &fog, int32_t x, int32_t y);

struct AutoMapView {
  float hero_x, hero_y;
  float scale;
  int32_t reach; /* in cells */
  bool disc;     /* the round minimap, faded out at its rim */
};

/* The reach that fills a screen this large, in scene units, at any turn of the
   map about its middle. */
int32_t automap_screen_reach(float width, float height, float scale);

/* The cells [first, last) of one axis within the hero's reach. */
struct AutoMapCells {
  int32_t first, last;
};
AutoMapCells automap_cells(float hero, int16_t origin, int32_t reach);

/* The locked vertex arrays, each with its own stride. */
struct AutoMapWriter {
  uint8_t *position;
  uint8_t *colour;
  uint32_t position_stride, colour_stride;
  uint32_t count, capacity;

  void write(const float (&at)[3], uint32_t argb);
};

/* A strip is its vertex count and then that many vertex indices. */
class AutoMapStrips {
public:
  AutoMapStrips(const AutoMapView &view, const AutoMapFog &fog,
                const AutoMapVertex *vertices);

  /* Adds `strip`, joined to the one added before it by two unseen vertices. */
  void add(const int16_t *strip, AutoMapWriter &out);

private:
  void join(int16_t index, AutoMapWriter &out) const;
  void place(const AutoMapVertex &vertex, float (&at)[3]) const;
  uint32_t faded(const AutoMapVertex &vertex) const;
  uint32_t coloured(const AutoMapVertex &vertex) const;

  const AutoMapView &view_;
  const AutoMapFog &fog_;
  const AutoMapVertex *vertices_;
  const int16_t *previous_ = nullptr;
  float rim_;  /* nothing shows past it */
  float fade_; /* and the fade starts here */
  /* Squared distances that need no root: whole below one, nothing past the
     other. */
  float inside_ = 0.0f, outside_ = INFINITY;
};

} // namespace x2::native
