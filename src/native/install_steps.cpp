#include "install_steps.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

namespace x2::native {

namespace {

bool is_zip(std::string_view name) {
  constexpr std::string_view kEnding = ".zip";
  return name.size() > kEnding.size() &&
         std::ranges::equal(name.substr(name.size() - kEnding.size()), kEnding,
                            {}, [](unsigned char c) {
                              return static_cast<char>(std::tolower(c));
                            });
}

} // namespace

void InstallSteps::go(Step step, std::string refusal, std::string title) {
  shown_.step = step;
  shown_.refusal = std::move(refusal);
  shown_.refused_title = std::move(title);
  shown_.copied = 0;
  shown_.total = 0;
  ++shown_.revision;
}

InstallSteps::Shown InstallSteps::shown() const {
  const std::scoped_lock lock(mutex_);
  return shown_;
}

bool InstallSteps::begin() {
  const std::scoped_lock lock(mutex_);
  shown_.found = device_.find();
  if (!shown_.found.directory.empty()) {
    go(Step::Done);
    return true;
  }
  go(shown_.found.folder ? Step::Archive : Step::Folder, shown_.found.refusal);
  return false;
}

void InstallSteps::choose_first() {
  const std::scoped_lock lock(mutex_);
  if (shown_.step == Step::Folder) {
    new_folder_ = true;
    device_.pick_folder();
  } else if (shown_.step == Step::Archive) {
    device_.pick_archive();
  }
}

void InstallSteps::choose_second() {
  const std::scoped_lock lock(mutex_);
  if (shown_.step != Step::Folder && shown_.step != Step::Archive)
    return;
  new_folder_ = false;
  device_.pick_folder();
}

void InstallSteps::folder_picked() {
  shown_.found = device_.find();
  if (!shown_.found.directory.empty()) {
    go(Step::Done);
  } else if (!shown_.found.refusal.empty()) {
    go(Step::Archive, shown_.found.refusal);
  } else if (new_folder_) {
    go(Step::Archive);
    device_.pick_archive();
  } else {
    go(Step::Archive,
       "Choose the ZIP of your PC installation to put the game there, or "
       "choose another folder.",
       "No game in that folder");
  }
}

void InstallSteps::give_up(const std::string &why) {
  device_.discard_copies();
  go(shown_.found.folder ? Step::Archive : Step::Folder, why);
}

void InstallSteps::unpack(const InstallDevice::Happened &archive) {
  if (!is_zip(archive.text)) {
    give_up("That is not a ZIP. Choose a ZIP of the installed PC game's "
            "folder.");
    return;
  }
  go(Step::Unpacking);
  judging_.start(archive.text, archive.unpack_to);
}

void InstallSteps::take(const InstallDevice::Happened &happened) {
  switch (happened.event) {
  case InstallDevice::Event::FolderPicked:
    folder_picked();
    break;
  case InstallDevice::Event::NothingPicked:
    if (shown_.step == Step::Copying)
      go(Step::Archive);
    break;
  case InstallDevice::Event::ArchiveCopied:
    unpack(happened);
    break;
  case InstallDevice::Event::GamePlaced:
    device_.discard_copies();
    shown_.found = device_.find();
    if (shown_.found.directory.empty())
      go(Step::Archive, shown_.found.refusal.empty()
                            ? "The game could not be read back from the folder."
                            : shown_.found.refusal);
    else
      go(Step::Done);
    break;
  case InstallDevice::Event::Failed:
    give_up(happened.text);
    break;
  }
}

void InstallSteps::advance() {
  const std::scoped_lock lock(mutex_);
  while (const auto happened = device_.next_event())
    take(*happened);
  if (const auto verdict = judging_.take_verdict()) {
    if (verdict->directory.empty()) {
      give_up(verdict->refusal);
    } else {
      go(Step::Placing);
      device_.place_game(verdict->directory);
    }
  }
  if (shown_.step == Step::Unpacking) {
    shown_.copied = judging_.written();
    shown_.total = judging_.total();
    return;
  }
  const InstallDevice::Copy copy = device_.copy();
  if (!copy.active)
    return;
  if (shown_.step == Step::Archive)
    go(Step::Copying);
  shown_.copied = copy.copied;
  shown_.total = copy.total;
}

} // namespace x2::native
