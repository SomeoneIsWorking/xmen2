/* automap_mesh.hpp has the contract. */
#include "automap_mesh.hpp"

#include "x87_exact.h"

#include <cmath>
#include <cstring>

namespace x2::native {
namespace {

constexpr float kFogPerUnit = 1.0f / 120.0f; /* 0x006e433c */
constexpr int32_t kFogCells = 82;
constexpr uint32_t kSeenBeside = 0x77u; /* a seen vertex next to unseen map */

/* The guest's __ftol: the low word of the truncated 64-bit integer. */
int32_t truncated(x87_real value) { return (int32_t)(int64_t)value; }

} // namespace

bool automap_unseen(const AutoMapFog &fog, float x, float y) {
  const int32_t column =
      truncated((x87_real)x * kFogPerUnit - fog.origin_x + 0.5f);
  const int32_t row =
      truncated((x87_real)y * kFogPerUnit - fog.origin_y + 0.5f);
  if (column < 0 || column >= kFogCells || row < 0 || row >= kFogCells) {
    return false;
  }
  const uint32_t bit = (uint32_t)(row * kFogCells + column);
  return ((fog.unseen[bit / 32u] >> (bit % 32u)) & 1u) != 0u;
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
  const float distance = (float)std::sqrt(dx * dx + dy * dy);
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
  const float x = vertex.x;
  const float y = vertex.y;
  if (automap_unseen(fog_, x, y)) {
    return 0xffu;
  }
  const uint32_t alpha = faded(vertex) << 24;
  if (automap_unseen(fog_, x - kAutoMapCellUnits, y) ||
      automap_unseen(fog_, x, y - kAutoMapCellUnits) ||
      automap_unseen(fog_, x + kAutoMapCellUnits, y) ||
      automap_unseen(fog_, x, y + kAutoMapCellUnits)) {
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
