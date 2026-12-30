#include "kept_maps.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace x2::save {
namespace {

constexpr std::array<std::uint8_t, 8> kMark = {'x', '2', 'm', 'a',
                                               'p', 's', '0', '1'};
constexpr std::uint32_t kMostMaps = 4096u;
constexpr std::uint32_t kMostBytes = 1u << 20;

/* As the game compares them. */
bool same_name(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) {
    return std::tolower(x) == std::tolower(y);
  });
}

class Writer {
public:
  void number(std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
      out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
  void text(std::string_view value) {
    number(static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
  }
  /* A record is mostly zeros: each run of them is its length, then the bytes
     that follow it up to the next one of four or more. */
  void record(const std::vector<std::uint8_t> &bytes) {
    number(static_cast<std::uint32_t>(bytes.size()));
    std::size_t at = 0;
    while (at < bytes.size()) {
      const std::size_t zeros = run(bytes, at);
      const std::size_t from = at + zeros;
      std::size_t to = from;
      while (to < bytes.size()) {
        const std::size_t next = run(bytes, to);
        if (next >= 4 || to + next == bytes.size())
          break;
        to += next + 1;
      }
      number(static_cast<std::uint32_t>(zeros));
      number(static_cast<std::uint32_t>(to - from));
      out.insert(out.end(), bytes.begin() + static_cast<std::ptrdiff_t>(from),
                 bytes.begin() + static_cast<std::ptrdiff_t>(to));
      at = to;
    }
  }
  std::vector<std::uint8_t> out;

private:
  static std::size_t run(const std::vector<std::uint8_t> &bytes,
                         std::size_t at) {
    std::size_t end = at;
    while (end < bytes.size() && bytes[end] == 0)
      end++;
    return end - at;
  }
};

/* Every read past the end or past a limit makes all that follow fail. */
class Reader {
public:
  explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

  std::uint32_t number(std::uint32_t most) {
    const std::span<const std::uint8_t> four = take(4);
    if (four.empty())
      return 0;
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
      value |= std::uint32_t{four[i]} << (8 * i);
    good_ = value <= most;
    return good_ ? value : 0;
  }
  std::string text() {
    const auto bytes = take(number(kMostBytes));
    return {bytes.begin(), bytes.end()};
  }
  std::vector<std::uint8_t> record() {
    std::vector<std::uint8_t> out;
    const std::uint32_t size = number(kMostBytes);
    while (good_ && out.size() < size) {
      const std::uint32_t zeros = number(kMostBytes);
      const auto rest = take(number(kMostBytes));
      good_ = good_ && zeros + rest.size() > 0 &&
              out.size() + zeros + rest.size() <= size;
      if (good_) {
        out.resize(out.size() + zeros);
        out.insert(out.end(), rest.begin(), rest.end());
      }
    }
    return out;
  }
  std::span<const std::uint8_t> take(std::size_t count) {
    good_ = good_ && count <= bytes_.size();
    if (!good_)
      return {};
    const auto taken = bytes_.first(count);
    bytes_ = bytes_.subspan(count);
    return taken;
  }
  bool good() const { return good_; }
  bool done() const { return good_ && bytes_.empty(); }

private:
  std::span<const std::uint8_t> bytes_;
  bool good_ = true;
};

} // namespace

void KeptMaps::keep(KeptMap map) {
  take(map.name);
  maps_.push_back(std::move(map));
}

bool KeptMaps::has(std::string_view name) const {
  return std::ranges::any_of(
      maps_, [&](const KeptMap &map) { return same_name(map.name, name); });
}

std::optional<KeptMap> KeptMaps::take(std::string_view name) {
  const auto found = std::ranges::find_if(
      maps_, [&](const KeptMap &map) { return same_name(map.name, name); });
  if (found == maps_.end())
    return std::nullopt;
  std::optional<KeptMap> out(std::move(*found));
  maps_.erase(found);
  return out;
}

std::vector<std::uint8_t> KeptMaps::packed() const {
  Writer writer;
  writer.out.assign(kMark.begin(), kMark.end());
  writer.number(static_cast<std::uint32_t>(maps_.size()));
  for (const KeptMap &map : maps_) {
    writer.text(map.name);
    writer.record(map.record);
    writer.number(static_cast<std::uint32_t>(map.entries.size()));
    for (const auto &names : map.entries) {
      writer.text(names[0]);
      writer.text(names[1]);
    }
  }
  return std::move(writer.out);
}

bool KeptMaps::unpack(std::span<const std::uint8_t> bytes) {
  maps_.clear();
  Reader reader(bytes);
  if (!std::ranges::equal(reader.take(kMark.size()), kMark))
    return false;
  std::vector<KeptMap> maps;
  for (std::uint32_t left = reader.number(kMostMaps); reader.good() && left > 0;
       --left) {
    KeptMap map;
    map.name = reader.text();
    map.record = reader.record();
    for (std::uint32_t entries = reader.number(kMostBytes);
         reader.good() && entries > 0; --entries) {
      std::string first = reader.text();
      map.entries.push_back({std::move(first), reader.text()});
    }
    maps.push_back(std::move(map));
  }
  if (!reader.done())
    return false;
  maps_ = std::move(maps);
  return true;
}

std::uint64_t digest_of(std::span<const std::uint8_t> bytes) {
  std::uint64_t digest = 14695981039346656037u;
  for (const std::uint8_t byte : bytes)
    digest = (digest ^ byte) * 1099511628211u;
  return digest;
}

} // namespace x2::save
