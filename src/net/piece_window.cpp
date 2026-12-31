#include "piece_window.hpp"

#include <algorithm>
#include <cmath>

namespace x2::net {
namespace {

/* Wireless ways lose now and then without being full, so a loss costs little
   and the window never gets as small as one that finds its way by loss alone.
 */
constexpr double kSmallest = 16.0;
constexpr double kAfterLoss = 0.8;
constexpr double kMorePerRound = 4.0;
/* Half a megabyte on the way. */
constexpr double kLargest = 512.0;
constexpr double kFirstWait = 0.5;
constexpr double kShortestWait = 0.03;
constexpr double kLongestWait = 2.0;

} // namespace

std::vector<std::uint64_t> PieceWindow::due(double now) {
  const double wait = round_ > 0.0 ? std::clamp(round_ + 4.0 * spread_,
                                                kShortestWait, kLongestWait)
                                   : kFirstWait;
  bool lost = false;
  for (auto at = asked_.begin(); at != asked_.end();) {
    if (now - at->second.at > wait) {
      again_.insert(at->first);
      at = asked_.erase(at);
      lost = true;
    } else {
      ++at;
    }
  }
  /* Everything lost in one round is one loss. */
  if (lost && now - cut_at_ > wait) {
    window_ = std::max(kSmallest, window_ * kAfterLoss);
    cut_at_ = now;
  }
  std::vector<std::uint64_t> out;
  while (static_cast<double>(asked_.size()) < window_) {
    if (!again_.empty()) {
      const std::uint64_t piece = *again_.begin();
      again_.erase(again_.begin());
      asked_[piece] = {now, false};
      out.push_back(piece);
    } else if (next_ < pieces_) {
      asked_[next_] = {now, true};
      out.push_back(next_++);
    } else {
      break;
    }
  }
  return out;
}

bool PieceWindow::came(std::uint64_t piece, double now) {
  const auto at = asked_.find(piece);
  if (at == asked_.end()) {
    /* Late, and about to be asked for again. */
    if (again_.erase(piece) == 0u) {
      return false;
    }
  } else {
    if (at->second.once) {
      const double took = now - at->second.at;
      spread_ = round_ > 0.0 ? spread_ * 0.75 + std::fabs(took - round_) * 0.25
                             : took / 2.0;
      round_ = round_ > 0.0 ? round_ * 0.875 + took * 0.125 : took;
    }
    asked_.erase(at);
  }
  /* Twice as many each round until the first loss, then a few more. */
  window_ = std::min(kLargest,
                     window_ + (cut_at_ < 0.0 ? 1.0 : kMorePerRound / window_));
  last_came_ = now;
  ++come_;
  return true;
}

void PieceWindow::again(std::uint64_t first, std::uint64_t count) {
  for (std::uint64_t piece = first; piece < first + count; ++piece) {
    again_.insert(piece);
  }
  come_ -= count;
}

} // namespace x2::net
