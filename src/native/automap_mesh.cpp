/* automap_mesh.hpp has the contract. */
#include "automap_mesh.hpp"

#include "x87_exact.h"

#include <cmath>
#include <cstring>

namespace x2::native {
namespace {

/* 0x006e433c, one part in 120, as a whole number of 2^-30. A map vertex is a
   whole number too, so the guest's sum for a cell is exact in 64 bits. */
constexpr float kFogPerUnit = 1.0f / 120.0f;
constexpr int kFogShift = 30;
constexpr int64_t kFogOne = int64_t{1} << kFogShift;
constexpr int64_t kFogStep = (int64_t)(kFogPerUnit * (float)kFogOne);
static_assert((float)kFogStep / (float)kFogOne == kFogPerUnit);
constexpr int32_t kFogCells = 82;
/* Far wider than the rounding of a distance to a float. */
constexpr float kRounding = 1e-5f;
constexpr uint32_t kSeenBeside = 0x77u; /* a seen vertex next to unseen map */

/* The guest's __ftol: the low word of the truncated 64-bit integer. */
int32_t truncated(x87_real value) { return (int32_t)(int64_t)value; }

/* A place on the map against the fog. */
class FogPlace {
public:
  FogPlace(const AutoMapFog &fog, int32_t x, int32_t y)
      : fog_(fog), column_(scaled(x, fog.origin_x)),
        row_(scaled(y, fog.origin_y)) {}

  /* Whether the ground `dx`, `dy` world units from it is unseen. */
  bool unseen(int32_t dx, int32_t dy) const {
    const int64_t column = cell(column_ + dx * kFogStep);
    const int64_t row = cell(row_ + dy * kFogStep);
    if ((uint64_t)column >= kFogCells || (uint64_t)row >= kFogCells) {
      return false;
    }
    const uint32_t bit = (uint32_t)(row * kFogCells + column);
    return ((fog_.unseen[bit / 32u] >> (bit % 32u)) & 1u) != 0u;
  }

private:
  static int64_t scaled(int32_t at, int16_t origin) {
    return at * kFogStep - origin * kFogOne + kFogOne / 2;
  }
  static int64_t cell(int64_t value) { return value / kFogOne; }

  const AutoMapFog &fog_;
  int64_t column_, row_;
};

} // namespace

bool automap_unseen(const AutoMapFog &fog, int32_t x, int32_t y) {
  return FogPlace(fog, x, y).unseen(0, 0);
}

int32_t automap_screen_reach(float width, float height, float scale) {
  const float corner = std::hypot(width, height) * 0.5f;
  /* The last cell of a reach is left out (automap_cells). */
  return (int32_t)std::ceil(corner / (scale * kAutoMapCellUnits)) + 1;
}

AutoMapCells automap_cells(float hero, int16_t origin, int32_t reach) {
  const int32_t cell = truncated((x87_real)hero * kAutoMapPerUnit - origin);
  AutoMapCells cells{cell - reach, cell + reach};
  if (cells.first < 0) {
    cells.first = 0;
  }
  if (cells.last >= kAutoMapCellsPerSide) {
    cells.last = kAutoMapCellsPerSide - 1;
  }
  return cells;
}

void AutoMapWriter::write(const float (&at)[3], uint32_t argb) {
  if (count >= capacity) {
    return;
  }
  std::memcpy(position, at, sizeof at);
  std::memcpy(colour, &argb, sizeof argb);
  position += position_stride;
  colour += colour_stride;
  count++;
}

AutoMapStrips::AutoMapStrips(const AutoMapView &view, const AutoMapFog &fog,
                             const AutoMapVertex *vertices)
    : view_(view), fog_(fog), vertices_(vertices) {
  const x87_real rim = (x87_real)(view.reach - 1) * kAutoMapCellUnits;
  rim_ = (float)rim;
  fade_ = (float)(rim - kAutoMapCellUnits);
  if (fade_ > 0.0f) {
    inside_ = fade_ * fade_ * (1.0f - kRounding);
    outside_ = rim_ * rim_ * (1.0f + kRounding);
  }
}

void AutoMapStrips::place(const AutoMapVertex &vertex, float (&at)[3]) const {
  const x87_real x = (x87_real)(float)vertex.x - view_.hero_x;
  const float y = (float)((x87_real)(float)vertex.y - view_.hero_y);
  at[0] = (float)(x * view_.scale);
  at[1] = 0.0f * view_.scale;
  at[2] = (float)((x87_real)y * view_.scale);
}

uint32_t AutoMapStrips::faded(const AutoMapVertex &vertex) const {
  const uint32_t alpha = vertex.colour >> 24;
  if (!view_.disc) {
    return alpha;
  }
  const x87_real dx = (x87_real)view_.hero_x - (float)vertex.x;
  const x87_real dy = (x87_real)view_.hero_y - (float)vertex.y;
  const x87_real squared = dx * dx + dy * dy;
  if (squared < inside_) {
    return alpha;
  }
  if (squared > outside_) {
    return 0u;
  }
  const float distance = (float)std::sqrt(squared);
  if (distance > rim_) {
    return 0u;
  }
  if (!(distance > fade_)) {
    return alpha;
  }
  const x87_real past = ((x87_real)distance - fade_) * kAutoMapPerUnit;
  const x87_real past_2 = past * past;
  const x87_real past_4 = past_2 * past_2;
  return (uint32_t)truncated((x87_real)alpha * (1.0f - past_4 * past_4));
}

uint32_t AutoMapStrips::coloured(const AutoMapVertex &vertex) const {
  const FogPlace place(fog_, vertex.x, vertex.y);
  if (place.unseen(0, 0)) {
    return 0xffu;
  }
  const uint32_t alpha = faded(vertex) << 24;
  constexpr auto kBeside = (int32_t)kAutoMapCellUnits;
  if (place.unseen(-kBeside, 0) || place.unseen(0, -kBeside) ||
      place.unseen(kBeside, 0) || place.unseen(0, kBeside)) {
    return alpha | kSeenBeside;
  }
  return alpha | (vertex.colour & 0xffffffu);
}

void AutoMapStrips::join(int16_t index, AutoMapWriter &out) const {
  float at[3];
  place(vertices_[index], at);
  out.write(at, 0u);
}

void AutoMapStrips::add(const int16_t *strip, AutoMapWriter &out) {
  if (previous_) {
    join(previous_[previous_[0]], out);
    join(strip[1], out);
  }
  for (int32_t i = 1; i <= strip[0]; i++) {
    const AutoMapVertex &vertex = vertices_[strip[i]];
    float at[3];
    place(vertex, at);
    out.write(at, coloured(vertex));
  }
  previous_ = strip;
}

} // namespace x2::native
