#include "mod_share.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <utility>

namespace x2::net {
namespace {

using namespace std::chrono_literals;

constexpr double kHereSeconds = 1.0;
/* Copies that spoke, on this network and by code. */
constexpr std::size_t kMostPeers = 64u;
constexpr int kDatagramsAtOnce = 1024;

double seconds() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

bool ModShare::start(FriendRoute *friends, std::string &error) {
  if (running_) {
    return true;
  }
  socket_.set_friends(friends);
  if (!socket_.open(mod_share::kPort)) {
    error = socket_.error();
    return false;
  }
  running_ = true;
  thread_ = std::thread([this] { run(); });
  return true;
}

void ModShare::stop() {
  running_ = false;
  if (thread_.joinable()) {
    thread_.join();
  }
}

void ModShare::offer(const mods::Digest &played, mods::Bytes document,
                     Things things) {
  const std::lock_guard hold(mutex_);
  const mods::Digest name = mods::digest_of(document);
  const auto size = static_cast<std::uint32_t>(document.size());
  things_ = std::move(things);
  things_[name] = {std::move(document), size};
  here_ = mod_share::Here{instance_, played, name, size};
}

std::optional<ModShare::Played> ModShare::heard(std::uint64_t instance) const {
  const std::lock_guard hold(mutex_);
  const auto at = peers_.find(instance);
  return at == peers_.end() ? std::nullopt : std::optional(at->second.played);
}

void ModShare::fetch(std::uint64_t instance, std::filesystem::path folder,
                     const std::vector<Wanted> &wanted) {
  /* Reads what is in the folder, so not with the lock. */
  auto download = std::make_unique<ModDownload>(std::move(folder), wanted);
  const std::lock_guard hold(mutex_);
  if (const auto at = peers_.find(instance); at != peers_.end()) {
    from_ = at->second.at;
  }
  download_ = std::move(download);
}

void ModShare::stop_fetching() {
  const std::lock_guard hold(mutex_);
  download_.reset();
}

std::optional<ModShare::Progress> ModShare::progress() const {
  const std::lock_guard hold(mutex_);
  if (!download_) {
    return std::nullopt;
  }
  return Progress{download_->complete(), download_->failure(),
                  download_->bytes(), download_->total()};
}

void ModShare::send(const lucent::net::Endpoint &to,
                    const mod_share::Message &message) {
  socket_.send(to, mod_share::encode(message));
}

void ModShare::answer(const lucent::net::Endpoint &to,
                      const mod_share::Get &get) {
  const auto at = things_.find(get.what);
  if (at == things_.end()) {
    send(to, mod_share::Gone{get.what});
    return;
  }
  const Thing &thing = at->second;
  if (get.at >= thing.size) {
    return;
  }
  const auto count = static_cast<std::size_t>(
      std::min<std::uint64_t>(mod_share::kPieceBytes, thing.size - get.at));
  mod_share::Piece piece{get.what, get.at, mods::Bytes(count)};
  if (const auto *bytes = std::get_if<mods::Bytes>(&thing.content)) {
    const auto from = bytes->begin() + static_cast<std::ptrdiff_t>(get.at);
    std::copy_n(from, count, piece.bytes.begin());
  } else {
    std::ifstream file(std::get<std::filesystem::path>(thing.content),
                       std::ios::binary);
    file.seekg(static_cast<std::streamoff>(get.at));
    file.read(reinterpret_cast<char *>(piece.bytes.data()),
              static_cast<std::streamsize>(count));
    if (!file) {
      send(to, mod_share::Gone{get.what});
      return;
    }
  }
  send(to, piece);
}

bool ModShare::receive(double now) {
  std::array<std::uint8_t, mod_share::kMaxDatagramBytes> buffer{};
  for (int count = 0; count < kDatagramsAtOnce; ++count) {
    const auto received = socket_.receive(buffer);
    if (!received) {
      return count != 0;
    }
    if (received->size > buffer.size()) {
      continue;
    }
    const auto message =
        mod_share::decode(std::span(buffer).first(received->size));
    if (!message) {
      continue;
    }
    if (const auto *here = std::get_if<mod_share::Here>(&*message)) {
      if (here->sender != instance_ &&
          (peers_.contains(here->sender) || peers_.size() < kMostPeers)) {
        peers_[here->sender] = {
            received->from,
            {here->played, here->document, here->document_size}};
      }
    } else if (const auto *get = std::get_if<mod_share::Get>(&*message)) {
      answer(received->from, *get);
    } else if (!download_ || received->from != from_) {
      continue;
    } else if (const auto *piece = std::get_if<mod_share::Piece>(&*message)) {
      download_->came(*piece, now);
    } else {
      download_->gone(std::get<mod_share::Gone>(*message).what);
    }
  }
  return true;
}

void ModShare::run() {
  double next_here = 0.0;
  while (running_) {
    bool busy = false;
    {
      const std::lock_guard hold(mutex_);
      const double now = seconds();
      busy = receive(now);
      if (here_ && now >= next_here) {
        next_here = now + kHereSeconds;
        socket_.broadcast(mod_share::encode(*here_));
      }
      if (download_) {
        for (const mod_share::Get &get : download_->due(now)) {
          send(from_, get);
        }
        busy = busy || (!download_->complete() && download_->failure().empty());
      }
    }
    std::this_thread::sleep_for(busy ? 1ms : 20ms);
  }
}

} // namespace x2::net
