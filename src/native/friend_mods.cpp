#include "friend_mods.hpp"

#include "../config/settings_store.h"
#include "guest_call.hpp"
#include "mod_session.hpp"
#include "mods_page.hpp"
#include "popup_question.hpp"
#include "retail_front_end.hpp"
#include "x2_log.h"
#include "xmen2_symbols.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace x2::lan {
namespace {

namespace fs = std::filesystem;
using mods::ModLibrary;

/* A copy that says nothing about mods is an older version, whose game is
   joined as before. */
constexpr double kHearSeconds = 5.0;

fs::path things_folder() { return fs::path(mods::mods_folder()) / ".friend"; }

template <typename Value> bool ready(const std::future<Value> &job) {
  return job.valid() &&
         job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

std::string megabytes(std::uint64_t bytes) {
  constexpr std::uint64_t kMega = 1024u * 1024u;
  return bytes < kMega ? "less than 1 MB"
                       : std::to_string((bytes + kMega / 2u) / kMega) + " MB";
}

mods::Bytes fetched_bytes(const mods::Digest &what) {
  std::ifstream file(net::ModDownload::place(things_folder(), what),
                     std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

} // namespace

void FriendMods::start(net::FriendRoute *friends) {
  std::error_code failed;
  fs::remove_all(things_folder(), failed);
  if (std::string error; !share_.start(friends, error)) {
    x2_log_info("lan: mods are not compared with friends': %s", error.c_str());
  }
}

void FriendMods::offer_own() {
  const bool offered = config::settings_store()->mods_shared != 0u;
  if (ready(own_job_)) {
    Own own = own_job_.get();
    own_ = own.played;
    share_.offer(own.played, std::move(own.document), std::move(own.things));
  }
  const unsigned number = mods::mods_in_play();
  if (own_job_.valid() || (own_number_ == number && own_offered_ == offered)) {
    return;
  }
  own_number_ = number;
  own_offered_ = offered;
  own_.reset();
  own_job_ = std::async(
      std::launch::async, [names = mods::mods_names_in_play(), offered] {
        const fs::path root = mods::mods_folder();
        const ModLibrary library(root);
        Own own;
        std::vector<mods::Manifest> held;
        mods::ModSet set;
        for (const std::string &name : names) {
          const auto manifest = library.manifest(name);
          if (!manifest) {
            continue;
          }
          mods::Bytes bytes = mods::write_manifest(*manifest);
          mods::SharedMod mod{name, mods::digest_of(bytes),
                              static_cast<std::uint32_t>(bytes.size()), 0u,
                              offered};
          for (const mods::ManifestFile &file : *manifest) {
            mod.size += file.size;
            if (offered) {
              const std::u8string folder(name.begin(), name.end());
              const std::u8string place(file.place.begin(), file.place.end());
              own.things[file.digest] = {root / folder / place, file.size};
            }
          }
          if (offered) {
            own.things[mod.digest] = {std::move(bytes), mod.manifest_size};
          }
          set.push_back(std::move(mod));
          held.push_back(*manifest);
        }
        own.played = mods::played_with(held);
        own.document = mods::write_set(set);
        return own;
      });
}

void FriendMods::begin(std::uint64_t host, const std::string &name,
                       double now) {
  problem_.clear();
  if (!running()) {
    at_ = At::Nowhere;
    return;
  }
  share_.stop_fetching();
  host_ = host;
  name_ = name;
  since_ = now;
  at_ = At::Hearing;
}

FriendMods::Step FriendMods::step() const {
  return at_ == At::Nowhere   ? Step::None
         : at_ == At::Refused ? Step::Refused
                              : Step::Working;
}

std::string FriendMods::words() const {
  if (at_ == At::Putting) {
    return "Adding mods...";
  }
  if (at_ != At::Files) {
    return {};
  }
  const auto progress = share_.progress();
  if (!progress || progress->total == 0u) {
    return "Stop Copying";
  }
  return "Stop Copying " +
         std::to_string(progress->bytes * 100u / progress->total) + "%";
}

void FriendMods::stop() {
  if (at_ == At::Files) {
    refuse({});
  }
}

void FriendMods::refuse(std::string why) {
  share_.stop_fetching();
  if (!why.empty()) {
    x2_log_info("lan: \"%s\" is not joined: %s", name_.c_str(), why.c_str());
  }
  problem_ = std::move(why);
  untold_ = problem_;
  at_ = At::Refused;
}

bool FriendMods::fetched() {
  const auto progress = share_.progress();
  if (!progress) {
    return false;
  }
  if (!progress->failure.empty()) {
    refuse("The mods were not copied. " + progress->failure);
    return false;
  }
  if (progress->done) {
    share_.stop_fetching();
  }
  return progress->done;
}

void FriendMods::hear(double now) {
  const auto heard = share_.heard(host_);
  if (!own_ || !heard) {
    if (own_ && now - since_ > kHearSeconds) {
      x2_log_info("lan: \"%s\" says nothing about mods", name_.c_str());
      at_ = At::Nowhere;
    }
    return;
  }
  if (heard->played == *own_) {
    at_ = At::Nowhere;
    return;
  }
  if (heard->document_size > mods::kLargestSet) {
    refuse("The friend's list of mods cannot be read.");
    return;
  }
  document_ = heard->document;
  share_.fetch(host_, things_folder(), {{document_, heard->document_size}});
  at_ = At::Listing;
}

void FriendMods::list() {
  if (!fetched()) {
    return;
  }
  auto set = mods::read_set(fetched_bytes(document_));
  if (!set) {
    refuse("The friend's list of mods cannot be read.");
    return;
  }
  set_ = std::move(*set);
  here_job_ = std::async(std::launch::async, [] {
    const ModLibrary library{fs::path(mods::mods_folder())};
    Here here;
    for (const mods::Mod &mod : library.list()) {
      if (const auto manifest = library.manifest(mod.name)) {
        here.emplace(mods::digest_of(mods::write_manifest(*manifest)),
                     mod.name);
      }
    }
    return here;
  });
  at_ = At::Looking;
}

void FriendMods::look() {
  if (!ready(here_job_)) {
    return;
  }
  here_ = here_job_.get();
  missing_.clear();
  for (const mods::SharedMod &mod : set_) {
    if (here_.contains(mod.digest)) {
      continue;
    }
    if (!mod.offered) {
      refuse(name_ + " plays with a mod that is not here and is not shared: " +
             mod.name + ".");
      return;
    }
    missing_.push_back(mod);
  }
  asked_ = false;
  at_ = At::Asking;
}

std::string FriendMods::missing_names() const {
  constexpr std::size_t kNamed = 3u;
  std::string names;
  for (std::size_t i = 0; i < std::min(missing_.size(), kNamed); ++i) {
    names += (i == 0u ? "" : ", ") + missing_[i].name;
  }
  if (missing_.size() > kNamed) {
    names += " and " + std::to_string(missing_.size() - kNamed) + " more";
  }
  return names;
}

void FriendMods::ask(const CPU &cpu) {
  namespace question = native::popup_question;
  if (missing_.empty()) {
    play(cpu);
    return;
  }
  if (question::any_up(cpu)) {
    return;
  }
  if (!asked_) {
    std::uint64_t size = 0u;
    for (const mods::SharedMod &mod : missing_) {
      size += mod.size;
    }
    const std::array<std::string, 2> entries{"Copy and join", "Do not join"};
    asked_ = question::open(
        cpu,
        name_ + " plays with mods that are not here: " + missing_names() +
            " (" + megabytes(size) + "). Copy them from " + name_ +
            "? Files from another player are only safe from somebody trusted.",
        entries);
    if (asked_) {
      question::focus(cpu, 1);
    }
    return;
  }
  if (question::chosen() != 0) {
    refuse({});
    return;
  }
  std::vector<net::Wanted> wanted;
  for (const mods::SharedMod &mod : missing_) {
    wanted.push_back({mod.digest, mod.manifest_size});
  }
  share_.fetch(host_, things_folder(), wanted);
  at_ = At::Manifests;
}

void FriendMods::read_manifests() {
  if (!fetched()) {
    return;
  }
  manifests_.clear();
  std::vector<net::Wanted> wanted;
  for (const mods::SharedMod &mod : missing_) {
    auto manifest = mods::read_manifest(fetched_bytes(mod.digest));
    std::uint64_t size = 0u;
    if (manifest) {
      for (const mods::ManifestFile &file : *manifest) {
        size += file.size;
        wanted.push_back({file.digest, file.size});
      }
    }
    if (!manifest || size != mod.size) {
      refuse("The mod " + mod.name + " cannot be used.");
      return;
    }
    manifests_.push_back(std::move(*manifest));
  }
  share_.fetch(host_, things_folder(), wanted);
  at_ = At::Files;
}

void FriendMods::put_in_place() {
  put_job_ =
      std::async(std::launch::async, [mods = missing_, manifests = manifests_,
                                      from = name_] {
        ModLibrary library{fs::path(mods::mods_folder())};
        Put put;
        for (std::size_t i = 0; i < mods.size() && put.why.empty(); ++i) {
          if (const auto name = library.take(manifests[i], mods[i].name, from,
                                             things_folder(), put.why)) {
            put.here[mods[i].digest] = *name;
          }
        }
        std::error_code failed;
        fs::remove_all(things_folder(), failed);
        return put;
      });
  at_ = At::Putting;
}

void FriendMods::play(const CPU &cpu) {
  std::vector<std::string> names;
  for (const mods::SharedMod &mod : set_) {
    names.push_back(here_.at(mod.digest));
  }
  x2_log_info("lan: playing with the %zu mod(s) of \"%s\"", names.size(),
              name_.c_str());
  mods::mods_play(std::move(names));
  friends_set_ = true;
  /* The list of heroes is made anew while the main menu is up, as before a
     save is loaded. */
  guest::GuestCall(cpu).cdecl_call(symbols::xmen2::Game_Reset);
  at_ = At::Nowhere;
}

void FriendMods::end() {
  if (std::exchange(friends_set_, false)) {
    x2_log_info("lan: the player's own mods count again");
    mods::mods_play(std::nullopt);
  }
}

void FriendMods::tell(const CPU &cpu) {
  namespace question = native::popup_question;
  if (!untold_.empty() && !question::any_up(cpu) &&
      question::open(cpu, untold_, std::array<std::string, 1>{"OK"})) {
    untold_.clear();
  }
}

void FriendMods::poll(const CPU &cpu, double now, bool playing) {
  if (!running()) {
    return;
  }
  offer_own();
  tell(cpu);
  if (playing && step() == Step::Working) {
    refuse({});
  }
  /* The question belongs to the main menu, and only there is the game made
     anew with other mods. */
  const bool main_menu = retail::FrontEnd::active_menu(cpu) == "main";
  switch (at_) {
  case At::Nowhere:
  case At::Refused:
    break;
  case At::Hearing:
    hear(now);
    break;
  case At::Listing:
    list();
    break;
  case At::Looking:
    look();
    break;
  case At::Asking:
    if (main_menu) {
      ask(cpu);
    }
    break;
  case At::Manifests:
    read_manifests();
    break;
  case At::Files:
    if (fetched()) {
      put_in_place();
    }
    break;
  case At::Putting:
    if (main_menu && ready(put_job_)) {
      Put put = put_job_.get();
      native::mods_page_refresh();
      if (!put.why.empty()) {
        refuse(std::move(put.why));
        break;
      }
      here_.merge(put.here);
      play(cpu);
    }
    break;
  }
}

} // namespace x2::lan
