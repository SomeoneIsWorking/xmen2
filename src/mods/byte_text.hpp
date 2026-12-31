#ifndef X2_MOD_BYTE_TEXT_HPP
#define X2_MOD_BYTE_TEXT_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/* Numbers, digests and short names written one after the other, little endian,
   for what two copies tell each other about mods. */
namespace x2::mods {

using Bytes = std::vector<std::uint8_t>;

template <std::unsigned_integral Value> void put(Bytes &out, Value value) {
  for (unsigned shift = 0; shift < sizeof(Value) * 8u; shift += 8u) {
    out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
}
inline void put(Bytes &out, std::span<const std::uint8_t> bytes) {
  out.insert(out.end(), bytes.begin(), bytes.end());
}
/* At most 65535 bytes. */
inline void put_text(Bytes &out, std::string_view text) {
  put(out, static_cast<std::uint16_t>(text.size()));
  out.insert(out.end(), text.begin(), text.end());
}

/* Reads the same; past the end everything is refused from then on. */
class ByteReader {
public:
  explicit ByteReader(std::span<const std::uint8_t> bytes) : left_(bytes) {}

  template <typename Value> Value number() {
    const auto bytes = take(sizeof(Value));
    Value value = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
      value =
          static_cast<Value>(value | static_cast<Value>(bytes[i]) << (i * 8u));
    }
    return value;
  }
  template <typename Array> Array array() {
    Array out{};
    const auto bytes = take(out.size());
    for (std::size_t i = 0; i < bytes.size(); ++i) {
      out[i] = bytes[i];
    }
    return out;
  }
  std::string text() {
    const auto bytes = take(number<std::uint16_t>());
    return {bytes.begin(), bytes.end()};
  }
  std::span<const std::uint8_t> rest() { return take(left_.size()); }

  bool good() const { return good_; }
  /* Everything was there, and nothing more. */
  bool finished() const { return good_ && left_.empty(); }

private:
  std::span<const std::uint8_t> take(std::size_t count) {
    if (!good_ || left_.size() < count) {
      good_ = false;
      return {};
    }
    const auto taken = left_.first(count);
    left_ = left_.subspan(count);
    return taken;
  }

  std::span<const std::uint8_t> left_;
  bool good_ = true;
};

} // namespace x2::mods

#endif
