#ifndef X2_PIECE_WINDOW_HPP
#define X2_PIECE_WINDOW_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

/* Which pieces of a download to ask for now: as many at once as the way
   carries, more while they come back, fewer when they stay away
   (plan 286). Pieces are numbered from 0. */
namespace x2::net {

class PieceWindow {
public:
  explicit PieceWindow(std::uint64_t pieces) : pieces_(pieces) {}

  /* The ones to ask for at `now`, in seconds. */
  std::vector<std::uint64_t> due(double now);
  /* True when `piece` is new; one that comes twice, or was not asked for, is
     nothing. */
  bool came(std::uint64_t piece, double now);
  /* Its content was wrong: `count` pieces from `first` are asked for anew. */
  void again(std::uint64_t first, std::uint64_t count);

  bool complete() const { return come_ == pieces_; }
  /* When the last piece came; 0 before the first. */
  double last_came() const { return last_came_; }

private:
  struct Asked {
    double at = 0.0;
    bool once = true;
  };

  std::uint64_t pieces_;
  std::uint64_t next_ = 0u;
  std::uint64_t come_ = 0u;
  std::set<std::uint64_t> again_;
  std::map<std::uint64_t, Asked> asked_;
  double window_ = 16.0;
  /* The way there and back, smoothed, and how much it varies. */
  double round_ = 0.0;
  double spread_ = 0.0;
  double cut_at_ = -1.0;
  double last_came_ = 0.0;
};

} // namespace x2::net

#endif
