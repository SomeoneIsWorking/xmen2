/* Android's way to an installation, over a stand-in for the device: what each
 * answer of the player leads to, with a real ZIP unpacked in between. */
#include "install_steps.hpp"
#include "install_zip_fixture.hpp"

#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <string>
#include <thread>

namespace {

namespace fs = std::filesystem;
using x2::native::InstallDevice;
using x2::native::InstallSteps;
using Event = InstallDevice::Event;
using Step = InstallSteps::Step;

int failures = 0;

void check(bool condition, const char *what) {
  std::printf("  %s  %s\n", condition ? "pass" : "FAIL", what);
  failures += condition ? 0 : 1;
}

class StandIn final : public InstallDevice {
public:
  Found find() override { return found; }
  void pick_folder() override { ++folders_asked; }
  void pick_archive() override { ++archives_asked; }
  void place_game(const std::string &directory) override { placed = directory; }
  void discard_copies() override { ++discarded; }
  std::optional<Happened> next_event() override {
    if (events.empty())
      return std::nullopt;
    Happened next = events.front();
    events.pop_front();
    return next;
  }
  Copy copy() override { return copying; }

  Found found;
  Copy copying;
  std::deque<Happened> events;
  std::string placed;
  int folders_asked = 0;
  int archives_asked = 0;
  int discarded = 0;
};

/* The unpacking is on a thread of its own. */
void advance_past(InstallSteps &steps, Step step) {
  for (int i = 0; i < 2000 && steps.shown().step == step; ++i) {
    steps.advance();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

void test_a_game_already_there_is_played() {
  StandIn device;
  device.found = {.directory = "/game", .saves = "/saves", .folder = true};
  InstallSteps steps(device);
  check(steps.begin() && steps.shown().step == Step::Done &&
            steps.shown().found.saves == "/saves",
        "a game that is there already asks nothing");
}

void test_a_new_folder_leads_to_the_zip() {
  StandIn device;
  InstallSteps steps(device);
  check(!steps.begin() && steps.shown().step == Step::Folder,
        "without a folder the first step is the folder");
  steps.choose_first();
  check(device.folders_asked == 1, "its button opens the folder picker");
  device.events.push_back({.event = Event::NothingPicked});
  steps.advance();
  check(steps.shown().step == Step::Folder, "picking nothing changes nothing");
  steps.choose_first();
  device.found.folder = true;
  device.events.push_back({.event = Event::FolderPicked});
  steps.advance();
  check(steps.shown().step == Step::Archive && device.archives_asked == 1 &&
            steps.shown().refusal.empty(),
        "a new folder goes straight on to the ZIP picker");
}

void test_an_old_folder_without_a_game_says_so() {
  StandIn device;
  InstallSteps steps(device);
  steps.begin();
  steps.choose_second();
  device.found.folder = true;
  device.events.push_back({.event = Event::FolderPicked});
  steps.advance();
  check(steps.shown().step == Step::Archive && device.archives_asked == 0 &&
            steps.shown().refused_title == "No game in that folder",
        "an old folder without a game says so and waits");
}

void test_a_zip_is_unpacked_and_placed(const fs::path &root) {
  const fs::path zip = root / "Game.ZIP";
  install_fixture::write_archive(
      zip,
      install_fixture::complete_install("XMen", install_fixture::executable()));
  StandIn device;
  device.found.folder = true;
  InstallSteps steps(device);
  steps.begin();
  steps.choose_first();
  device.copying = {.active = true, .copied = 1, .total = 4};
  steps.advance();
  check(steps.shown().step == Step::Copying && steps.shown().total == 4,
        "the copy of the ZIP is shown");
  device.copying = {};
  const fs::path unpacked = root / "unpacked";
  device.events.push_back(
      {Event::ArchiveCopied, zip.string(), unpacked.string()});
  steps.advance();
  check(steps.shown().step == Step::Unpacking, "then it is unpacked");
  advance_past(steps, Step::Unpacking);
  check(steps.shown().step == Step::Placing &&
            device.placed == (unpacked / "XMen").string(),
        "what was unpacked is placed in the player's folder");
  device.found.directory = "/tree/game";
  device.events.push_back({.event = Event::GamePlaced});
  steps.advance();
  check(steps.shown().step == Step::Done && device.discarded == 1,
        "and is played from there, with the copies gone");
}

void test_a_bad_zip_is_refused(const fs::path &root) {
  StandIn device;
  device.found.folder = true;
  InstallSteps steps(device);
  steps.begin();
  device.events.push_back({Event::ArchiveCopied, "game.rar", ""});
  steps.advance();
  check(steps.shown().step == Step::Archive && device.discarded == 1 &&
            steps.shown().refusal.starts_with("That is not a ZIP"),
        "another kind of file is refused by its name");
  const fs::path zip = root / "empty.zip";
  install_fixture::write_archive(zip, {{"readme.txt", "no game"}});
  device.events.push_back(
      {Event::ArchiveCopied, zip.string(), (root / "nothing").string()});
  steps.advance();
  advance_past(steps, Step::Unpacking);
  check(steps.shown().step == Step::Archive && device.discarded == 2 &&
            steps.shown().refusal.find("XMen2.exe") != std::string::npos,
        "a ZIP without the game is refused and nothing is kept");
}

} // namespace

int main() {
  const fs::path root = fs::current_path() / "install-steps-test";
  fs::remove_all(root);
  fs::create_directories(root);
  test_a_game_already_there_is_played();
  test_a_new_folder_leads_to_the_zip();
  test_an_old_folder_without_a_game_says_so();
  test_a_zip_is_unpacked_and_placed(root);
  test_a_bad_zip_is_refused(root);
  fs::remove_all(root);
  std::printf("install_steps: %s\n", failures ? "FAILED" : "passed");
  return failures ? 1 : 0;
}
