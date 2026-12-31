#ifndef X2_MOD_SHARE_PROTOCOL_HPP
#define X2_MOD_SHARE_PROTOCOL_HPP

/*
 * What two copies say about mods, on a UDP port of its own (plan 286).
 *
 *   header  "X2MD", form, kind
 *   Here    sender instance (u64), what its game is played with (digest), the
 *           document that names it (digest, size u32)
 *   Get     digest of a thing, where in it (u64): one piece is asked for
 *   Piece   digest, where, its bytes
 *   Gone    digest: there is no such thing here, or it is not given
 *
 * Everything but Here is asked for by the digest of its content, so whoever
 * asked can tell that it is whole and what was promised. Whoever wants a thing
 * asks for each piece, again when it stays away; the other side keeps nothing.
 */

#include "mod_manifest.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace x2::net::mod_share {

inline constexpr std::uint16_t kPort = 5167u;
inline constexpr std::size_t kPieceBytes = 1024u;
inline constexpr std::size_t kMaxDatagramBytes = 1200u;

struct Here {
  std::uint64_t sender = 0u;
  mods::Digest played{};
  mods::Digest document{};
  std::uint32_t document_size = 0u;
  bool operator==(const Here &) const = default;
};
struct Get {
  mods::Digest what{};
  std::uint64_t at = 0u;
  bool operator==(const Get &) const = default;
};
struct Piece {
  mods::Digest what{};
  std::uint64_t at = 0u;
  mods::Bytes bytes;
  bool operator==(const Piece &) const = default;
};
struct Gone {
  mods::Digest what{};
  bool operator==(const Gone &) const = default;
};
using Message = std::variant<Here, Get, Piece, Gone>;

mods::Bytes encode(const Message &message);
/* None for anything else, or anything cut short. */
std::optional<Message> decode(std::span<const std::uint8_t> datagram);

} // namespace x2::net::mod_share

#endif
