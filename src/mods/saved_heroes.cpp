#include "saved_heroes.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace x2::mods {
namespace {

constexpr std::string_view kMark = "X2-ADDED-HEROES1";
constexpr std::size_t kNumberBytes = 4u;

/* Tells whether the part belongs to the save before it. */
std::uint32_t sum_of(std::span<const std::uint8_t> bytes) {
  std::uint32_t sum = 2166136261u;
  for (const std::uint8_t byte : bytes) {
    sum = (sum ^ byte) * 16777619u;
  }
  return sum;
}

void put(std::vector<std::uint8_t> &out, std::size_t number) {
  for (std::size_t i = 0; i < kNumberBytes; ++i) {
    out.push_back(static_cast<std::uint8_t>(number >> (8u * i)));
  }
}

/* Reads on from `at`, never past the end. */
struct Reader {
  std::span<const std::uint8_t> bytes;
  std::size_t at;

  std::optional<std::span<const std::uint8_t>> take(std::size_t count) {
    if (count > bytes.size() - at) {
      return std::nullopt;
    }
    at += count;
    return bytes.subspan(at - count, count);
  }
  std::optional<std::size_t> number() {
    const auto taken = take(kNumberBytes);
    if (!taken) {
      return std::nullopt;
    }
    std::size_t out = 0;
    for (std::size_t i = 0; i < kNumberBytes; ++i) {
      out |= std::size_t{(*taken)[i]} << (8u * i);
    }
    return out;
  }
};

std::vector<SavedHero> read_from(Reader in) {
  std::vector<SavedHero> heroes;
  const auto count = in.number();
  for (std::size_t i = 0; count && i < *count; ++i) {
    const auto name_bytes = in.number();
    const auto name = name_bytes ? in.take(*name_bytes) : std::nullopt;
    const auto size = name ? in.number() : std::nullopt;
    const std::size_t at = in.at;
    const auto bytes = size ? in.take(*size) : std::nullopt;
    if (!bytes) {
      return {};
    }
    heroes.push_back(
        {{name->begin(), name->end()}, {bytes->begin(), bytes->end()}, at});
  }
  return heroes;
}

} // namespace

std::vector<std::uint8_t> heroes_section(std::span<const std::uint8_t> save,
                                         const std::vector<SavedHero> &heroes) {
  std::vector<std::uint8_t> out;
  if (heroes.empty()) {
    return out;
  }
  out.assign(kMark.begin(), kMark.end());
  put(out, sum_of(save));
  put(out, heroes.size());
  for (const SavedHero &hero : heroes) {
    put(out, hero.name.size());
    out.insert(out.end(), hero.name.begin(), hero.name.end());
    put(out, hero.bytes.size());
    out.insert(out.end(), hero.bytes.begin(), hero.bytes.end());
  }
  return out;
}

std::vector<SavedHero> heroes_saved(std::span<const std::uint8_t> buffer) {
  auto from = buffer.begin();
  while (true) {
    const auto mark =
        std::search(from, buffer.end(), kMark.begin(), kMark.end());
    if (mark == buffer.end()) {
      return {};
    }
    const auto before = static_cast<std::size_t>(mark - buffer.begin());
    Reader in{buffer, before + kMark.size()};
    if (in.number() == sum_of(buffer.first(before))) {
      return read_from(in);
    }
    from = mark + 1;
  }
}

} // namespace x2::mods
