#include "mod_download.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

namespace x2::net {
namespace {

namespace fs = std::filesystem;
using mod_share::kPieceBytes;

/* Nothing came for this long. */
constexpr double kSilentSeconds = 20.0;
constexpr const char *kDisk =
    "The files could not be written. The disk may be full.";

} // namespace

fs::path ModDownload::place(const fs::path &folder, const mods::Digest &what) {
  return folder / lucent::content::sha256_hex(what);
}

fs::path ModDownload::part(const Thing &thing) const {
  fs::path path = place(folder_, thing.what);
  path += ".part";
  return path;
}

ModDownload::ModDownload(fs::path folder, const std::vector<Wanted> &wanted)
    : folder_(std::move(folder)) {
  std::error_code failed;
  fs::create_directories(folder_, failed);
  std::uint64_t pieces = 0u;
  std::uint64_t missing = 0u;
  for (const Wanted &one : wanted) {
    if (at_.contains(one.what)) {
      continue;
    }
    at_[one.what] = things_.size();
    Thing thing;
    thing.what = one.what;
    thing.size = one.size;
    thing.first = pieces;
    total_ += one.size;
    std::string error;
    const fs::path done = place(folder_, one.what);
    if (fs::exists(done, failed) &&
        lucent::content::sha256_file(done, error) == one.what) {
      bytes_ += one.size;
    } else {
      thing.pieces = (one.size + kPieceBytes - 1u) / kPieceBytes;
      pieces += thing.pieces;
      missing += one.size;
      ++left_;
    }
    things_.push_back(std::move(thing));
  }
  window_ = PieceWindow(pieces);
  const fs::space_info space = fs::space(folder_, failed);
  /* The mod is put together from them, so twice their size. */
  if (!failed && space.available / 2u < missing) {
    failure_ = "There is not enough room on the disk.";
    return;
  }
  for (Thing &thing : things_) {
    if (thing.pieces == 0u && thing.size == 0u &&
        !fs::exists(place(folder_, thing.what), failed)) {
      std::ofstream(part(thing), std::ios::binary | std::ios::trunc).close();
      finish(thing);
    }
  }
}

ModDownload::Thing *ModDownload::holding(std::uint64_t piece) {
  /* Things without pieces share their first with the next one. */
  const auto after =
      std::ranges::upper_bound(things_, piece, {}, &Thing::first);
  for (auto at = after; at != things_.begin();) {
    --at;
    if (at->pieces != 0u) {
      return &*at;
    }
  }
  return nullptr;
}

std::vector<mod_share::Get> ModDownload::due(double now) {
  std::vector<mod_share::Get> out;
  if (!failure_.empty() || left_ == 0u) {
    return out;
  }
  if (began_ < 0.0) {
    began_ = now;
  }
  if (now - std::max(began_, window_.last_came()) > kSilentSeconds) {
    failure_ = "The connection to the friend broke off.";
    return out;
  }
  for (const std::uint64_t piece : window_.due(now)) {
    if (const Thing *thing = holding(piece)) {
      out.push_back({thing->what, (piece - thing->first) * kPieceBytes});
    }
  }
  return out;
}

void ModDownload::came(const mod_share::Piece &piece, double now) {
  const auto at = at_.find(piece.what);
  if (at == at_.end() || !failure_.empty()) {
    return;
  }
  Thing &thing = things_[at->second];
  if (piece.at % kPieceBytes != 0u || piece.at >= thing.size ||
      piece.bytes.size() !=
          std::min<std::uint64_t>(kPieceBytes, thing.size - piece.at) ||
      thing.pieces == 0u ||
      !window_.came(thing.first + piece.at / kPieceBytes, now)) {
    return;
  }
  if (!thing.file.is_open()) {
    thing.file.open(part(thing), std::ios::binary | std::ios::in |
                                     std::ios::out | std::ios::trunc);
  }
  thing.file.seekp(static_cast<std::streamoff>(piece.at));
  thing.file.write(reinterpret_cast<const char *>(piece.bytes.data()),
                   static_cast<std::streamsize>(piece.bytes.size()));
  if (!thing.file) {
    failure_ = kDisk;
    return;
  }
  bytes_ += piece.bytes.size();
  if (++thing.come == thing.pieces) {
    thing.file.close();
    finish(thing);
  }
}

void ModDownload::finish(Thing &thing) {
  std::error_code failed;
  std::string error;
  if (lucent::content::sha256_file(part(thing), error) != thing.what) {
    if (std::exchange(thing.spoiled, true) || thing.pieces == 0u) {
      failure_ = "A file came damaged twice.";
      return;
    }
    bytes_ -= thing.size;
    thing.come = 0u;
    window_.again(thing.first, thing.pieces);
    return;
  }
  fs::rename(part(thing), place(folder_, thing.what), failed);
  if (failed) {
    failure_ = kDisk;
    return;
  }
  --left_;
}

void ModDownload::gone(const mods::Digest &what) {
  const auto at = at_.find(what);
  if (at != at_.end() &&
      things_[at->second].come < things_[at->second].pieces) {
    failure_ = "The friend no longer shares it.";
  }
}

} // namespace x2::net
