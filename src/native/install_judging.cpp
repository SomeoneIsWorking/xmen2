#include "install_judging.hpp"

#include "install_picker.h"

#include <array>
#include <stdexcept>
#include <utility>

namespace x2::native {

InstallJudging::~InstallJudging() {
  stop_ = true;
  if (thread_.joinable())
    thread_.join();
}

void InstallJudging::start(std::string selection,
                           std::string unpack_to) {
  if (running())
    return;
  done_ = false;
  written_ = 0;
  total_ = 0;
  verdict_ = {};
  thread_ = std::thread{
      [this, chosen = std::move(selection),
                         place = std::move(unpack_to)] { judge(chosen, place); }};
}

void InstallJudging::judge(const std::string &selection,
                           const std::string &unpack_to) {
  std::array<char, 4096> directory{};
  std::array<char, 512> reason{};
  const auto unpacked = [this](std::uint64_t written, std::uint64_t total) {
    if (stop_)
      throw std::runtime_error{"the setup screen was closed"};
    written_ = written;
    total_ = total;
  };
  if (install_picker_resolve_selection(selection.c_str(),
                                       unpack_to.empty() ? nullptr
                                                         : unpack_to.c_str(),
                                       directory.data(), directory.size(),
                                       reason.data(), reason.size(),
                                       unpacked)) {
    verdict_.directory = directory.data();
  } else {
    verdict_.refusal = reason[0]
                           ? reason.data()
                           : "That is not a usable X-Men Legends II install.";
  }
  done_ = true;
}

std::optional<InstallJudging::Verdict> InstallJudging::take_verdict() {
  if (!running() || !done_)
    return std::nullopt;
  thread_.join();
  return std::move(verdict_);
}

} // namespace x2::native
