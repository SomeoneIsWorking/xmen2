#pragma once

#include "install_judging.hpp"

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace x2::native {

/* What the steps of Android's setup ask of the device: the folder the player
 * picked, the system's pickers, and the copies between them. The calls that
 * start something return at once; what came of it is an event. */
class InstallDevice {
public:
  struct Found {
    std::string directory; /* A game that can be played; empty for none. */
    std::string saves;     /* Its saves and settings; empty for the app's. */
    std::string refusal;   /* Why a game that is there cannot be played. */
    bool folder = false;   /* The player has picked a folder. */
  };
  enum class Event : std::uint8_t {
    FolderPicked,
    NothingPicked,
    ArchiveCopied, /* `text` is the ZIP, `unpack_to` a place to unpack it. */
    GamePlaced,    /* The game is in the player's folder. */
    Failed,        /* `text` says why. */
  };
  struct Happened {
    Event event = Event::NothingPicked;
    std::string text;
    std::string unpack_to;
  };
  struct Copy {
    bool active = false;
    std::uint64_t copied = 0;
    std::uint64_t total = 0;
  };

  InstallDevice() = default;
  virtual ~InstallDevice() = default;
  InstallDevice(const InstallDevice &) = delete;
  InstallDevice &operator=(const InstallDevice &) = delete;
  InstallDevice(InstallDevice &&) = delete;
  InstallDevice &operator=(InstallDevice &&) = delete;

  virtual Found find() = 0;
  virtual void pick_folder() = 0;
  virtual void pick_archive() = 0;
  virtual void place_game(const std::string &directory) = 0;
  /* Removes the copied ZIP and what was unpacked of it. */
  virtual void discard_copies() = 0;
  virtual std::optional<Happened> next_event() = 0;
  virtual Copy copy() = 0;
};

/* Android's way to an installation: a folder on shared storage, then a ZIP
 * copied in, unpacked and placed there. The screen shows `shown()`; another
 * thread calls advance(), so that it goes on while the app is out of sight. */
class InstallSteps {
public:
  enum class Step : std::uint8_t {
    Folder,
    Archive,
    Copying,
    Unpacking,
    Placing,
    Done,
  };
  struct Shown {
    Step step = Step::Folder;
    std::string refused_title;
    std::string refusal;
    std::uint64_t copied = 0;
    std::uint64_t total = 0;
    InstallDevice::Found found;
    /* Moves with everything above but the amounts. */
    unsigned revision = 0;
  };

  explicit InstallSteps(InstallDevice &device) : device_(device) {}

  /* Looks for a game that is there already; whether there is one. */
  bool begin();
  /* The filled button of Folder and Archive, or the outlined one. */
  void choose_first();
  void choose_second();
  void advance();
  Shown shown() const;

private:
  void go(InstallSteps::Step step, std::string refusal = {},
          std::string title = {});
  void take(const InstallDevice::Happened &happened);
  void folder_picked();
  void unpack(const InstallDevice::Happened &archive);
  void give_up(const std::string &why);

  InstallDevice &device_;
  InstallJudging judging_;
  mutable std::mutex mutex_;
  Shown shown_;
  bool new_folder_ = false;
};

} // namespace x2::native
