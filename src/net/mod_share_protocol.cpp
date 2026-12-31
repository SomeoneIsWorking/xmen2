#include "mod_share_protocol.hpp"

#include <array>

namespace x2::net::mod_share {
namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'X', '2', 'M', 'D'};
constexpr std::uint8_t kForm = 1u;
enum Kind : std::uint8_t { kHere = 1u, kGet = 2u, kPiece = 3u, kGone = 4u };

} // namespace

mods::Bytes encode(const Message &message) {
  mods::Bytes out(kMagic.begin(), kMagic.end());
  out.push_back(kForm);
  if (const auto *here = std::get_if<Here>(&message)) {
    out.push_back(kHere);
    mods::put(out, here->sender);
    mods::put(out, std::span(here->played));
    mods::put(out, std::span(here->document));
    mods::put(out, here->document_size);
  } else if (const auto *get = std::get_if<Get>(&message)) {
    out.push_back(kGet);
    mods::put(out, std::span(get->what));
    mods::put(out, get->at);
  } else if (const auto *piece = std::get_if<Piece>(&message)) {
    out.push_back(kPiece);
    mods::put(out, std::span(piece->what));
    mods::put(out, piece->at);
    mods::put(out, std::span(piece->bytes));
  } else {
    out.push_back(kGone);
    mods::put(out, std::span(std::get<Gone>(message).what));
  }
  return out;
}

std::optional<Message> decode(std::span<const std::uint8_t> datagram) {
  mods::ByteReader reader(datagram);
  if (reader.array<std::array<std::uint8_t, 4>>() != kMagic ||
      reader.number<std::uint8_t>() != kForm) {
    return std::nullopt;
  }
  Message message;
  switch (reader.number<std::uint8_t>()) {
  case kHere: {
    Here here;
    here.sender = reader.number<std::uint64_t>();
    here.played = reader.array<mods::Digest>();
    here.document = reader.array<mods::Digest>();
    here.document_size = reader.number<std::uint32_t>();
    message = here;
    break;
  }
  case kGet: {
    Get get;
    get.what = reader.array<mods::Digest>();
    get.at = reader.number<std::uint64_t>();
    message = get;
    break;
  }
  case kPiece: {
    Piece piece;
    piece.what = reader.array<mods::Digest>();
    piece.at = reader.number<std::uint64_t>();
    const auto bytes = reader.rest();
    if (bytes.empty() || bytes.size() > kPieceBytes) {
      return std::nullopt;
    }
    piece.bytes.assign(bytes.begin(), bytes.end());
    message = std::move(piece);
    break;
  }
  case kGone:
    message = Gone{reader.array<mods::Digest>()};
    break;
  default:
    return std::nullopt;
  }
  return reader.finished() ? std::optional(std::move(message)) : std::nullopt;
}

} // namespace x2::net::mod_share
