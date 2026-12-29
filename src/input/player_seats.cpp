#include "player_seats.hpp"

#include "dinput_pad.h"
#include "dinput_pad_virtual.h"
#include "dinput_system.h"
#include "settings_store.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace x2::input {
namespace {

using lucent::player_devices::Device;
using lucent::player_devices::Place;
using x2::config::kSettingsUnassigned;
using x2::config::Settings;

constexpr std::string_view kKeyboardId = "keyboard-";
constexpr std::string_view kNotThere = "the device is not connected";
constexpr std::string_view kRefused = "player 1 would be left with no device";
/* How long a used device's row stays lit. */
constexpr std::chrono::milliseconds kInUse{400};

std::optional<unsigned> keyboard_set(std::string_view id) {
  for (unsigned i = 0; i < x2::config::kSettingsKeyboardProfiles; ++i) {
    if (id == keyboard_device_id(i)) {
      return i;
    }
  }
  return std::nullopt;
}

std::optional<std::size_t> seat(std::optional<unsigned> player) {
  return player ? std::optional<std::size_t>(*player) : std::nullopt;
}

std::optional<unsigned> number(std::optional<std::size_t> player) {
  return player ? std::optional(static_cast<unsigned>(*player)) : std::nullopt;
}

std::vector<Place> saved_places(const Settings &settings) {
  std::vector<Place> places;
  for (unsigned i = 0; i < x2::config::kSettingsKeyboardProfiles; ++i) {
    if (settings.keyboard_player[i] >= 0) {
      places.push_back({keyboard_device_id(i), Kind::keyboard,
                        static_cast<std::size_t>(settings.keyboard_player[i])});
    }
  }
  for (const auto &controller : settings.controller) {
    if (controller.id[0] != '\0' && controller.player >= 0) {
      places.push_back({controller.id, Kind::gamepad,
                        static_cast<std::size_t>(controller.player)});
    }
  }
  return places;
}

void write_places(const std::vector<Place> &places, Settings *settings) {
  for (auto &player : settings->keyboard_player) {
    player = kSettingsUnassigned;
  }
  for (auto &controller : settings->controller) {
    controller = {};
    controller.player = kSettingsUnassigned;
  }
  std::size_t slot = 0;
  for (const Place &place : places) {
    if (const auto set = keyboard_set(place.id)) {
      settings->keyboard_player[*set] = static_cast<std::int8_t>(place.player);
    } else if (slot < std::size(settings->controller) &&
               place.id.size() < x2::config::kSettingsDeviceId) {
      auto &controller = settings->controller[slot++];
      std::memcpy(controller.id, place.id.data(), place.id.size());
      controller.player = static_cast<std::int8_t>(place.player);
    }
  }
}

} // namespace

std::string keyboard_device_id(unsigned set) {
  return std::string(kKeyboardId) + std::to_string(set + 1u);
}

PlayerSeats &player_seats() {
  static PlayerSeats seats;
  return seats;
}

void PlayerSeats::reset() {
  const std::lock_guard<std::mutex> hold(lock_);
  seats_ = Seats(kPlayers);
  restored_ = false;
  plugged_.clear();
  keyboards_plugged_ = false;
  last_use_.clear();
  stepping_.reset();
  changes_ = 0u;
  touch_ = false;
}

void PlayerSeats::refresh(const Settings &settings) {
  const std::lock_guard<std::mutex> hold(lock_);
  if (!restored_) {
    seats_.restore(saved_places(settings));
  }
  if (const bool there = dinput_system_keyboard_present() != 0;
      there != keyboards_plugged_) {
    keyboards_plugged_ = there;
    ++changes_;
    for (unsigned i = 0; i < x2::config::kSettingsKeyboardProfiles; ++i) {
      const std::string id = keyboard_device_id(i);
      if (there) {
        seats_.arrived({id, Kind::keyboard, true});
      } else {
        seats_.left(id);
      }
    }
  }
  std::map<std::string, int> present;
  for (int pad = 0; pad < DINPUT_PAD_MAX; ++pad) {
    const char *id = dinput_pad_persistent_id(pad);
    if (id == nullptr) {
      continue;
    }
    /* A synthetic pad is there only once the control channel names it. */
    if (dinput_pad_persistent_id_is_stable(pad) != 0 || plugged_.contains(id)) {
      present.emplace(id, pad);
    }
  }
  for (const auto &[id, pad] : plugged_) {
    if (!present.contains(id)) {
      seats_.left(id);
      ++changes_;
    }
  }
  for (const auto &[id, pad] : present) {
    if (!plugged_.contains(id)) {
      seats_.arrived({id, Kind::gamepad, true});
      seats_.assign_on_arrival(id, 0);
      ++changes_;
    }
  }
  plugged_ = std::move(present);
  if (!restored_) {
    restored_ = true;
    /* A file that leaves player 1 with nothing to play with. */
    if (!seats_.device_of(0, Kind::keyboard) &&
        !seats_.device_of(0, Kind::gamepad)) {
      seats_.assign(keyboard_device_id(0), 0);
    }
  }
}

std::vector<SeatDevice> PlayerSeats::list() const {
  const auto now = std::chrono::steady_clock::now();
  std::vector<SeatDevice> out;
  for (const Seats::Seated &seated : seats_.devices()) {
    SeatDevice device;
    device.id = seated.device.id;
    device.kind = seated.device.kind;
    device.player = number(seated.player);
    device.connected = seated.connected;
    device.keyboard = keyboard_set(device.id).value_or(0u);
    if (const auto at = plugged_.find(device.id); at != plugged_.end()) {
      device.pad = at->second;
      const char *name = dinput_pad_name(device.pad);
      device.name = name != nullptr ? name : "";
    }
    const auto use = last_use_.find(device.id);
    device.in_use = use != last_use_.end() && now - use->second < kInUse;
    out.push_back(std::move(device));
  }
  std::stable_partition(out.begin(), out.end(), [](const SeatDevice &device) {
    return device.kind == Kind::gamepad;
  });
  return out;
}

std::vector<SeatDevice> PlayerSeats::devices() {
  const std::lock_guard<std::mutex> hold(lock_);
  return list();
}

std::optional<SeatDevice> PlayerSeats::device(unsigned player, Kind kind) {
  const std::lock_guard<std::mutex> hold(lock_);
  for (const SeatDevice &device : list()) {
    if (device.player == player && device.kind == kind) {
      return device;
    }
  }
  return std::nullopt;
}

bool PlayerSeats::own_pad_ready() const {
  const auto own = seats_.device_of(0, Kind::gamepad);
  return own && plugged_.contains(own->id);
}

std::array<int, PlayerSeats::kPlayers> PlayerSeats::pads() {
  const std::lock_guard<std::mutex> hold(lock_);
  std::array<int, kPlayers> out{};
  for (unsigned player = 0; player < kPlayers; ++player) {
    const auto held = seats_.device_of(player, Kind::gamepad);
    const auto at = held ? plugged_.find(held->id) : plugged_.end();
    out[player] = at == plugged_.end() ? -1 : at->second;
  }
  const int drawn = dinput_pad_virtual_slot();
  if (touch_ && drawn >= 0) {
    for (int &pad : out) {
      pad = pad == drawn ? -1 : pad;
    }
    out[0] = drawn;
  }
  return out;
}

std::array<int, PlayerSeats::kPlayers> PlayerSeats::keyboards() {
  const std::lock_guard<std::mutex> hold(lock_);
  std::array<int, kPlayers> out{};
  for (unsigned player = 0; player < kPlayers; ++player) {
    const auto held = seats_.device_of(player, Kind::keyboard);
    const auto set = held ? keyboard_set(held->id) : std::nullopt;
    out[player] = set ? static_cast<int>(*set) : -1;
  }
  return out;
}

std::uint8_t PlayerSeats::holders() {
  const std::lock_guard<std::mutex> hold(lock_);
  std::uint8_t out = touch_ ? 1u : 0u;
  for (const Seats::Seated &seated : seats_.devices()) {
    if (seated.player) {
      out |= static_cast<std::uint8_t>(1u << *seated.player);
    }
  }
  return out;
}

bool PlayerSeats::plays_with_pad(unsigned player) {
  const std::lock_guard<std::mutex> hold(lock_);
  if (player == 0u && touch_) {
    return true;
  }
  const auto device = seats_.device_of(player);
  return device && device->kind == Kind::gamepad;
}

std::optional<unsigned> PlayerSeats::player_of(std::string_view id) const {
  return number(seats_.player_of(id));
}

bool PlayerSeats::commit(Settings &settings, Seats next, std::string *why) {
  /* What player 1 plays with has to be in the file, chosen or not. */
  const std::vector<Place> chosen = next.places();
  if (std::none_of(chosen.begin(), chosen.end(),
                   [](const Place &place) { return place.player == 0u; })) {
    if (const auto device = next.device_of(0)) {
      next.assign(device->id, 0);
    }
  }
  const Settings before = settings;
  write_places(next.places(), &settings);
  char reason[256] = "";
  if (x2::config::settings_store_save(reason, sizeof reason) == 0) {
    settings = before;
    *why = reason;
    return false;
  }
  seats_ = std::move(next);
  ++changes_;
  return true;
}

bool PlayerSeats::assign(Settings &settings, std::string_view id,
                         std::optional<unsigned> player, std::string *why) {
  const std::lock_guard<std::mutex> hold(lock_);
  Seats next = seats_;
  if (!next.assign(id, seat(player))) {
    *why = kRefused;
    return false;
  }
  return commit(settings, std::move(next), why);
}

bool PlayerSeats::step(Settings &settings, std::string_view id, int direction,
                       std::string *why) {
  const std::lock_guard<std::mutex> hold(lock_);
  if (!stepping_ || stepping_->id != id || stepping_->changes != changes_) {
    stepping_ = Stepping{std::string(id), seats_, changes_};
  }
  const auto place = [](std::optional<unsigned> player) {
    return player ? *player + 1u : 0u;
  };
  constexpr unsigned kChoices = kPlayers + 1u;
  const unsigned from = place(player_of(id));
  for (unsigned i = 1; i < kChoices; ++i) {
    const unsigned at = (from + (direction < 0 ? kChoices - i : i)) % kChoices;
    const auto player = at == 0u ? std::nullopt : std::optional(at - 1u);
    Seats next = stepping_->before;
    if (!next.assign(id, seat(player))) {
      continue; /* Player 1's only device stays. */
    }
    if (!commit(settings, std::move(next), why)) {
      return false;
    }
    stepping_->changes = changes_;
    return true;
  }
  *why = kRefused;
  return false;
}

bool PlayerSeats::step_keyboard(Settings &settings, unsigned player,
                                int direction, std::string *why) {
  const std::lock_guard<std::mutex> hold(lock_);
  /* None, then the sets this player may hold. */
  const auto held = seats_.device_of(player, Kind::keyboard);
  std::vector<std::string> choices{""};
  std::size_t at = 0;
  for (unsigned i = 0; i < x2::config::kSettingsKeyboardProfiles; ++i) {
    std::string id = keyboard_device_id(i);
    const auto owner = player_of(id);
    if (!owner || *owner == player) {
      if (held && held->id == id) {
        at = choices.size();
      }
      choices.push_back(std::move(id));
    }
  }
  const std::size_t count = choices.size();
  for (std::size_t i = 1; i < count; ++i) {
    const std::string &id =
        choices[(at + (direction < 0 ? count - i : i)) % count];
    Seats next = seats_;
    if (id.empty() ? !next.assign(held->id, std::nullopt)
                   : !next.assign(id, player)) {
      continue;
    }
    return commit(settings, std::move(next), why);
  }
  *why = "no other keyboard is free";
  return false;
}

bool PlayerSeats::take_pad(Settings &settings, unsigned player,
                           std::uint32_t joystick, std::string *why) {
  const std::lock_guard<std::mutex> hold(lock_);
  const int pad = dinput_pad_for_joystick_id(joystick);
  const auto at =
      std::find_if(plugged_.begin(), plugged_.end(),
                   [pad](const auto &one) { return one.second == pad; });
  if (pad < 0 || at == plugged_.end()) {
    *why = "not a controller a player can hold";
    return false;
  }
  Seats next = seats_;
  if (!next.assign(at->first, player)) {
    *why = kRefused;
    return false;
  }
  return commit(settings, std::move(next), why);
}

bool PlayerSeats::release_pad(Settings &settings, unsigned player,
                              std::string *why) {
  const std::lock_guard<std::mutex> hold(lock_);
  const auto held = seats_.device_of(player, Kind::gamepad);
  if (!held) {
    return true;
  }
  Seats next = seats_;
  if (!next.assign(held->id, std::nullopt)) {
    *why = kRefused;
    return false;
  }
  return commit(settings, std::move(next), why);
}

bool PlayerSeats::go_on(Settings &settings, std::string_view id) {
  const std::lock_guard<std::mutex> hold(lock_);
  Seats next = seats_;
  std::string why;
  if (!next.go_on(id) || !commit(settings, std::move(next), &why)) {
    return false;
  }
  touch_ = false;
  return true;
}

std::optional<unsigned> PlayerSeats::join(Settings &settings,
                                          std::string_view id,
                                          std::uint32_t playing) {
  const std::lock_guard<std::mutex> hold(lock_);
  Seats next = seats_;
  std::string why;
  const auto player = next.join(id, playing);
  if (!player || !commit(settings, std::move(next), &why)) {
    return std::nullopt;
  }
  return number(player);
}

bool PlayerSeats::assign_slot(int pad, unsigned player) {
  const std::lock_guard<std::mutex> hold(lock_);
  const char *id = dinput_pad_persistent_id(pad);
  if (id == nullptr) {
    return false;
  }
  if (!plugged_.contains(id)) {
    seats_.arrived({id, Kind::gamepad, false});
    plugged_.emplace(id, pad);
  }
  ++changes_;
  return seats_.assign(id, player);
}

bool PlayerSeats::clear_pad(unsigned player) {
  const std::lock_guard<std::mutex> hold(lock_);
  const auto held = seats_.device_of(player, Kind::gamepad);
  ++changes_;
  return !held || seats_.assign(held->id, std::nullopt);
}

void PlayerSeats::used(std::string_view id) {
  const std::lock_guard<std::mutex> hold(lock_);
  seats_.used(id);
  last_use_.insert_or_assign(std::string(id), std::chrono::steady_clock::now());
  if (player_of(id) == 0u) {
    touch_ = false;
  }
}

Start PlayerSeats::start(std::string_view id, std::uint32_t playing) {
  const std::lock_guard<std::mutex> hold(lock_);
  return seats_.start(id, playing);
}

std::optional<unsigned> PlayerSeats::would_join(std::string_view id,
                                                std::uint32_t playing) {
  const std::lock_guard<std::mutex> hold(lock_);
  Seats next = seats_;
  return number(next.join(id, playing));
}

void PlayerSeats::touch(bool touched) {
  const std::lock_guard<std::mutex> hold(lock_);
  /* Drawn controls are ready for a first tap, unless player 1 has a
     controller in hand. */
  if (touched || !own_pad_ready()) {
    touch_ = true;
  }
}

bool PlayerSeats::touch_plays() {
  const std::lock_guard<std::mutex> hold(lock_);
  return touch_;
}

} // namespace x2::input
