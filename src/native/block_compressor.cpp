/* See block_compressor.hpp. */
#include "block_compressor.hpp"

#include <algorithm>
#include <cfloat>
#include <cstddef>
#include <utility>

namespace x2::native {
namespace {

using Color = std::array<float, 3>;

constexpr std::size_t kPixels = 16u;
constexpr int kRounds = 8;
/* How much each colour counts, against green. */
constexpr Color kWeight = {0.2125F / 0.7154F, 1.0F, 0.0721F / 0.7154F};
constexpr Color kUnweight = {0.7154F / 0.2125F, 1.0F, 0.7154F / 0.0721F};
constexpr Color kLevels = {31.0F, 63.0F, 31.0F};

int whole(double value) { return static_cast<int>(value); }
int nearest(double value) { return whole(value + 0.5); }

Color operator-(const Color &a, const Color &b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
Color operator*(const Color &a, const Color &b) {
  return {a[0] * b[0], a[1] * b[1], a[2] * b[2]};
}
double dot(const Color &a, const Color &b) {
  return double{a[0]} * b[0] + double{a[1]} * b[1] + double{a[2]} * b[2];
}
Color between(const Color &a, const Color &b, float part) {
  Color out;
  for (std::size_t c = 0; c < 3u; c++)
    out[c] = a[c] + part * (b[c] - a[c]);
  return out;
}

/* Floyd and Steinberg's shares of a pixel's error, inside the block. */
template <typename Add> void spread(std::size_t pixel, Add add) {
  const std::size_t column = pixel & 3u;
  if (column != 3u)
    add(pixel + 1u, 7.0F / 16.0F);
  if (pixel >= 12u)
    return;
  if (column != 0u)
    add(pixel + 3u, 3.0F / 16.0F);
  add(pixel + 4u, 5.0F / 16.0F);
  if (column != 3u)
    add(pixel + 5u, 1.0F / 16.0F);
}

/* The two ends of `steps` shades that lie closest to the colours: from the
   diagonal of their box that fits best, moved by Newton's method. */
std::pair<Color, Color> color_ends(const std::array<Color, kPixels> &colors,
                                   int steps) {
  Color low = kWeight;
  Color high = {0.0F, 0.0F, 0.0F};
  for (const Color &p : colors) {
    for (std::size_t c = 0; c < 3u; c++) {
      low[c] = std::min(low[c], p[c]);
      high[c] = std::max(high[c], p[c]);
    }
  }
  const Color size = high - low;
  const double length = dot(size, size);
  if (length < FLT_MIN)
    return {low, high};
  {
    const double scale = 1.0 / length;
    std::array<double, 4> fit{};
    for (const Color &p : colors) {
      std::array<double, 3> along;
      for (std::size_t c = 0; c < 3u; c++) {
        const double middle = (double{low[c]} + high[c]) * 0.5;
        along[c] = (p[c] - middle) * (size[c] * scale);
      }
      const std::array<double, 4> diagonal = {
          along[0] + along[1] + along[2], along[0] + along[1] - along[2],
          along[0] - along[1] + along[2], along[0] - along[1] - along[2]};
      for (std::size_t d = 0; d < 4u; d++)
        fit[d] += diagonal[d] * diagonal[d];
    }
    std::size_t best = 0;
    for (std::size_t d = 1; d < 4u; d++)
      if (static_cast<float>(fit[d]) > static_cast<float>(fit[best]))
        best = d;
    if (best & 2u)
      std::swap(low[1], high[1]);
    if (best & 1u)
      std::swap(low[2], high[2]);
  }
  if (length < 1.0 / 4096.0)
    return {low, high};

  const float last = static_cast<float>(steps - 1);
  for (int round = 0; round < kRounds; round++) {
    const Color way = high - low;
    const double span = dot(way, way);
    if (span < 1.0 / 4096.0)
      break;
    const double scale = last / span;
    Color low_moves{}, high_moves{};
    double low_weight = 0.0, high_weight = 0.0;
    for (const Color &p : colors) {
      const double at = dot(p - low, way) * scale;
      const int step = std::clamp(nearest(at), 0, steps - 1);
      const float to_high = static_cast<float>(step) / last;
      const float to_low = 1.0F - to_high;
      const Color error = between(low, high, to_high) - p;
      low_weight += to_low * 0.125 * to_low;
      high_weight += to_high * 0.125 * to_high;
      for (std::size_t c = 0; c < 3u; c++) {
        low_moves[c] += to_low * 0.125F * error[c];
        high_moves[c] += to_high * 0.125F * error[c];
      }
    }
    for (std::size_t c = 0; c < 3u; c++) {
      if (low_weight > 0.0)
        low[c] -= static_cast<float>(low_moves[c] / low_weight);
      if (high_weight > 0.0)
        high[c] -= static_cast<float>(high_moves[c] / high_weight);
    }
    const auto still = [](float move) { return move * move < 1.0F / 65536.0F; };
    if (std::all_of(low_moves.begin(), low_moves.end(), still) &&
        std::all_of(high_moves.begin(), high_moves.end(), still))
      break;
  }
  return {low, high};
}

std::uint16_t pack565(const Color &color) {
  std::array<int, 3> part;
  for (std::size_t c = 0; c < 3u; c++)
    part[c] = nearest(std::clamp(color[c], 0.0F, 1.0F) * kLevels[c]);
  return static_cast<std::uint16_t>(part[0] << 11 | part[1] << 5 | part[2]);
}

Color unpack565(std::uint16_t color) {
  return {static_cast<float>(color >> 11) / kLevels[0],
          static_cast<float>(color >> 5 & 63) / kLevels[1],
          static_cast<float>(color & 31) / kLevels[2]};
}

void put16(std::uint8_t *out, std::uint32_t value) {
  out[0] = static_cast<std::uint8_t>(value);
  out[1] = static_cast<std::uint8_t>(value >> 8);
}
void put32(std::uint8_t *out, std::uint32_t value) {
  put16(out, value);
  put16(out + 2, value >> 16);
}

void compress_colors(const BlockPixels &pixels, bool transparent,
                     std::uint8_t *out) {
  const auto hidden = [&](std::size_t i) { return pixels[i][3] < 0.5F; };
  int steps = 4;
  if (transparent) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < kPixels; i++)
      count += hidden(i);
    if (count == kPixels) {
      put32(out, 0xFFFF0000u);
      put32(out + 4, 0xFFFFFFFFu);
      return;
    }
    steps = count ? 3 : 4;
  }

  std::array<Color, kPixels> shown;
  std::array<Color, kPixels> error{};
  for (std::size_t i = 0; i < kPixels; i++) {
    std::array<float, 3> left;
    for (std::size_t c = 0; c < 3u; c++) {
      const float wanted = pixels[i][c] + error[i][c];
      const float got =
          static_cast<float>(nearest(wanted * kLevels[c])) / kLevels[c];
      left[c] = wanted - got;
      shown[i][c] = got * kWeight[c];
    }
    spread(i, [&](std::size_t to, float share) {
      for (std::size_t c = 0; c < 3u; c++)
        error[to][c] += left[c] * share;
    });
  }

  const auto [first, second] = color_ends(shown, steps);
  std::uint16_t a = pack565(first * kUnweight);
  std::uint16_t b = pack565(second * kUnweight);
  if (steps == 4 && a == b) {
    put16(out, a);
    put16(out + 2, b);
    put32(out + 4, 0u);
    return;
  }
  /* Four shades are told from three by the first end being the larger. */
  if ((steps == 3) != (a <= b))
    std::swap(a, b);
  put16(out, a);
  put16(out + 2, b);

  std::array<Color, 4> shade;
  shade[0] = unpack565(a) * kWeight;
  shade[1] = unpack565(b) * kWeight;
  static constexpr std::array<std::uint32_t, 4> kOfThree = {0, 2, 1, 1};
  static constexpr std::array<std::uint32_t, 4> kOfFour = {0, 2, 3, 1};
  shade[2] = between(shade[0], shade[1], steps == 3 ? 0.5F : 1.0F / 3.0F);
  shade[3] = between(shade[0], shade[1], 2.0F / 3.0F);
  const auto &order = steps == 3 ? kOfThree : kOfFour;
  const Color way = shade[1] - shade[0];
  const double scale = a != b ? (steps - 1) / dot(way, way) : 0.0;

  std::uint32_t picked = 0;
  error = {};
  for (std::size_t i = 0; i < kPixels; i++) {
    std::uint32_t shade_index = 3u;
    if (steps == 4 || !hidden(i)) {
      Color wanted;
      for (std::size_t c = 0; c < 3u; c++)
        wanted[c] = pixels[i][c] * kWeight[c] + error[i][c];
      const double at = dot(wanted - shade[0], way) * scale;
      shade_index = order[static_cast<std::size_t>(
          std::clamp(nearest(at), 0, steps - 1))];
      const Color left = wanted - shade[shade_index];
      spread(i, [&](std::size_t to, float share) {
        for (std::size_t c = 0; c < 3u; c++)
          error[to][c] += left[c] * share;
      });
    }
    picked |= shade_index << (2u * i);
  }
  put32(out + 4, picked);
}

/* The two ends of `steps` values that lie closest to the block's; with six,
   0 and 1 are there besides and do not count. */
std::pair<float, float> alpha_ends(const std::array<float, kPixels> &alpha,
                                   int steps) {
  const bool six = steps == 6;
  float low = 1.0F, high = 0.0F;
  for (const float a : alpha) {
    if (!six || a > 0.0F)
      low = std::min(low, a);
    if (!six || a < 1.0F)
      high = std::max(high, a);
  }
  const float last = static_cast<float>(steps - 1);
  for (int round = 0; round < kRounds; round++) {
    const double span = double{high} - low;
    if (span < 1.0 / 256.0)
      break;
    const double scale = last / span;
    double low_moves = 0.0, high_moves = 0.0;
    double low_weight = 0.0, high_weight = 0.0;
    for (const float a : alpha) {
      const double at = (double{a} - low) * scale;
      if (six && ((at <= 0.0 && a <= low * 0.5F) ||
                  (at >= last && a >= (high + 1.0F) * 0.5F)))
        continue;
      const double to_high = std::clamp(nearest(at), 0, steps - 1) / last;
      const double to_low = 1.0 - to_high;
      const double error = a - (low * to_low + high * to_high);
      low_moves += error * to_low;
      high_moves += error * to_high;
      low_weight += to_low * to_low;
      high_weight += to_high * to_high;
    }
    if (low_weight > 0.0)
      low += static_cast<float>(low_moves / low_weight);
    if (high_weight > 0.0)
      high += static_cast<float>(high_moves / high_weight);
    if (low > high)
      std::swap(low, high);
    if (low_moves * low_moves < 1.0 / 64.0 &&
        high_moves * high_moves < 1.0 / 64.0)
      break;
  }
  return {std::clamp(low, 0.0F, 1.0F), std::clamp(high, 0.0F, 1.0F)};
}

void compress_alpha(const BlockPixels &pixels, std::uint8_t *out) {
  std::array<float, kPixels> alpha;
  std::array<float, kPixels> error{};
  float low = pixels[0][3], high = pixels[0][3];
  for (std::size_t i = 0; i < kPixels; i++) {
    const float wanted = pixels[i][3] + error[i];
    alpha[i] = static_cast<float>(nearest(wanted * 255.0F)) / 255.0F;
    low = std::min(low, alpha[i]);
    high = std::max(high, alpha[i]);
    spread(i, [&](std::size_t to, float share) {
      error[to] += (wanted - alpha[i]) * share;
    });
  }
  std::fill(out, out + 8, std::uint8_t{0});
  if (low == 1.0F) {
    out[0] = out[1] = 0xFFu;
    return;
  }
  const int steps = low == 0.0F || high == 1.0F ? 6 : 8;
  const auto [first, second] = alpha_ends(alpha, steps);
  int a = nearest(first * 255.0F);
  int b = nearest(second * 255.0F);
  if (steps == 8 && a == b) {
    out[0] = out[1] = static_cast<std::uint8_t>(a);
    return;
  }
  /* Eight values are told from six by the first end being the larger. */
  if (steps == 8)
    std::swap(a, b);
  out[0] = static_cast<std::uint8_t>(a);
  out[1] = static_cast<std::uint8_t>(b);

  std::array<float, 8> value{};
  value[0] = static_cast<float>(a) / 255.0F;
  value[1] = static_cast<float>(b) / 255.0F;
  for (int i = 1; i < steps - 1; i++)
    value[static_cast<std::size_t>(i) + 1u] =
        (value[0] * static_cast<float>(steps - 1 - i) +
         value[1] * static_cast<float>(i)) /
        static_cast<float>(steps - 1);
  if (steps == 6)
    value[7] = 1.0F;
  const float last = static_cast<float>(steps - 1);
  const double scale =
      value[0] != value[1] ? last / (double{value[1]} - value[0]) : 0.0;

  std::uint64_t picked = 0;
  error = {};
  for (std::size_t i = 0; i < kPixels; i++) {
    const float wanted = pixels[i][3] + error[i];
    const double at = (double{wanted} - value[0]) * scale;
    std::size_t index;
    if (at <= 0.0) {
      index = steps == 6 && wanted <= value[0] * 0.5F ? 6u : 0u;
    } else if (at >= last) {
      index = steps == 6 && wanted >= (value[1] + 1.0F) * 0.5F ? 7u : 1u;
    } else {
      const int step = nearest(at);
      index = step == 0           ? 0u
              : step == steps - 1 ? 1u
                                  : static_cast<std::size_t>(step) + 1u;
    }
    picked |= std::uint64_t{index} << (3u * i);
    spread(i, [&](std::size_t to, float share) {
      error[to] += (wanted - value[index]) * share;
    });
  }
  put16(out + 2, static_cast<std::uint32_t>(picked));
  put32(out + 4, static_cast<std::uint32_t>(picked >> 16));
}

} // namespace

void compress_dxt1(const BlockPixels &pixels, std::uint8_t *out) {
  compress_colors(pixels, true, out);
}

void compress_dxt3(const BlockPixels &pixels, std::uint8_t *out) {
  std::uint64_t picked = 0;
  std::array<float, kPixels> error{};
  for (std::size_t i = 0; i < kPixels; i++) {
    const float wanted = pixels[i][3] + error[i];
    const int step = std::clamp(nearest(wanted * 15.0F), 0, 15);
    picked |= static_cast<std::uint64_t>(step) << (4u * i);
    spread(i, [&](std::size_t to, float share) {
      error[to] += (wanted - static_cast<float>(step) / 15.0F) * share;
    });
  }
  put32(out, static_cast<std::uint32_t>(picked));
  put32(out + 4, static_cast<std::uint32_t>(picked >> 32));
  compress_colors(pixels, false, out + 8);
}

void compress_dxt5(const BlockPixels &pixels, std::uint8_t *out) {
  compress_alpha(pixels, out);
  compress_colors(pixels, false, out + 8);
}

} // namespace x2::native
