#include "game_update_words.hpp"

#include <algorithm>
#include <cmath>

namespace x2::native {
namespace {

using self_update::Status;
using self_update::Step;

constexpr std::string_view kInMainMenu = "In the Main Menu";

std::string this_is(const std::string &mine) {
  return mine.empty() ? "This is a developer build" : "This is version " + mine;
}

/* The release's notes, after what the page says itself. */
std::string with_notes(std::string text, const Status &status) {
  if (!status.not_installable.empty()) {
    text += "\nThis copy does not update itself: " + status.not_installable +
            ". The download page has the new version.";
  }
  if (!status.notes.empty()) {
    text += "\n" + status.notes;
  }
  return text;
}

} // namespace

GameUpdateWords game_update_words(const Status &status, std::string_view own,
                                  bool playing) {
  const std::string mine(own);
  const std::string &newest = status.newest;
  GameUpdateWords out;
  const auto offer = [&](GameUpdateAct act, std::string value) {
    if (!status.installable) {
      out.act = GameUpdateAct::Check;
      out.value = "Check Again";
    } else if (playing) {
      out.value = kInMainMenu;
    } else {
      out.act = act;
      out.value = std::move(value);
    }
  };
  if (!newest.empty() && status.step != Step::Current) {
    out.news = "Version " + newest + " is out";
  }
  switch (status.step) {
  case Step::Idle:
    out.act = GameUpdateAct::Check;
    out.value = "Check Now";
    out.text = status.returned_from.empty()
                   ? this_is(mine) + "."
                   : "Version " + status.returned_from +
                         " did not start, so version " + mine + " is back.";
    break;
  case Step::Checking:
    out.value = "Checking...";
    out.text = this_is(mine) + ".";
    break;
  case Step::Current:
    out.act = GameUpdateAct::Check;
    out.value = "Up to Date";
    out.text = this_is(mine) + ", the newest.";
    break;
  case Step::Available:
    offer(GameUpdateAct::Install, "Install " + newest);
    out.text = with_notes(out.news + ". " + this_is(mine) + ".", status);
    break;
  case Step::Downloading:
    out.value = "Downloading " +
                std::to_string(std::lround(
                    100.0 * std::clamp(status.fraction, 0.0, 1.0))) +
                "%";
    out.text = with_notes("The game restarts when it is done.", status);
    break;
  case Step::Preparing:
    out.value = "Preparing...";
    out.text = with_notes("The game restarts when it is done.", status);
    break;
  case Step::Ready:
    offer(GameUpdateAct::Restart, "Restart");
    out.news = "Version " + newest + " is ready";
    out.text =
        with_notes(out.news + " and starts with the next restart.", status);
    break;
  case Step::Failed:
    if (newest.empty()) {
      out.act = GameUpdateAct::Check;
      out.value = "Try Again";
      out.text = "Could not look for a new version: " + status.error + ".";
    } else {
      offer(GameUpdateAct::Install, "Try Again");
      out.text =
          "Could not install version " + newest + ": " + status.error + ".";
    }
    break;
  }
  return out;
}

} // namespace x2::native
