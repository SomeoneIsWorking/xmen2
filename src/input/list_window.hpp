#ifndef X2_LIST_WINDOW_HPP
#define X2_LIST_WINDOW_HPP

#include <algorithm>
#include <optional>

/* A long list behind a page's fixed rows. A menu of the game holds 175 items,
   so the list has only `slots` rows, behind the page's `before` own ones, and
   they stand for `count` entries from `first` on. */
namespace x2::input {

struct ListWindow {
  int before = 0;
  int slots = 0;
  int count = 0;
  int first = 0;

  bool holds(int row) const { return row >= before && row < before + slots; }
  int entry_of(int row) const { return row - before + first; }
  int row_of(int entry) const { return entry - first + before; }

  void fit() { first = std::clamp(first, 0, std::max(0, count - slots)); }

  /* The game's ring of rows took the focus from `was` to `now`. The row it
     belongs on where that left the list's last or first row but not the
     list. */
  std::optional<int> stepped(int was, int now) {
    const int last = before + slots - 1;
    const int most = std::max(0, count - slots);
    if (was == last && now == 0 && first < most) {
      ++first;
      return last;
    }
    if (was == before && now == before - 1 && first > 0) {
      --first;
      return before;
    }
    if (was == 0 && now == last) {
      first = most;
    }
    return std::nullopt;
  }

  /* The lines on screen are now those of the entries from `from` to `to`, none
     when `to` is less. The row of the focused one, or of the nearest that has
     one still. */
  int shown(int from, int to, int focused_row) {
    const int entry = entry_of(focused_row);
    if (from <= to) {
      first = std::clamp(first, to - slots + 1, std::max(from, to - slots + 1));
    }
    fit();
    return holds(focused_row)
               ? std::clamp(row_of(entry), before, before + slots - 1)
               : focused_row;
  }
};

} // namespace x2::input

#endif
