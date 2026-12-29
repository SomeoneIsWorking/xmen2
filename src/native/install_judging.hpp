#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>

namespace x2::native {

/* Judges one selection (install_picker_resolve_selection) on a thread of its
 * own, so the setup screen keeps drawing while a ZIP of gigabytes unpacks.
 * One at a time; ending the object stops an unpacking under way and waits. */
class InstallJudging {
public:
  struct Verdict {
    std::string directory; /* The installation; empty when refused. */
    std::string refusal;   /* In a line; any further lines are details. */
  };

  InstallJudging() = default;
  ~InstallJudging();
  InstallJudging(const InstallJudging &) = delete;
  InstallJudging &operator=(const InstallJudging &) = delete;
  InstallJudging(InstallJudging &&) = delete;
  InstallJudging &operator=(InstallJudging &&) = delete;

  /* A ZIP is unpacked into the fresh `unpack_to`, or where the platform keeps
   * one when that is empty. */
  void start(std::string selection, std::string unpack_to = {});
  bool running() const { return thread_.joinable(); }
  /* Once, when it is done. */
  std::optional<Verdict> take_verdict();

  /* Bytes written of a ZIP being unpacked; `total` is 0 until known. */
  std::uint64_t written() const { return written_; }
  std::uint64_t total() const { return total_; }

private:
  void judge(const std::string &selection, const std::string &unpack_to);

  std::thread thread_;
  std::atomic<bool> stop_ = false;
  std::atomic<bool> done_ = false;
  std::atomic<std::uint64_t> written_ = 0;
  std::atomic<std::uint64_t> total_ = 0;
  Verdict verdict_;
};

} // namespace x2::native
