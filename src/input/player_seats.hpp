#ifndef X2_PLAYER_SEATS_HPP
#define X2_PLAYER_SEATS_HPP

#include "settings.h"

#include "lucent/player_devices.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/* Which keyboard and controller play for which player. The rule is Lucent's
   (lucent/player_devices.h); this owner tells it what is plugged in, keeps the
   player's choices in the settings, and says which inventory slot each player
   reads. A set of keys is a keyboard of its own. The drawn touch controls are
   no device of the rule: they play for player 1, beside what player 1 holds. */
namespace x2::input {

using lucent::player_devices::Kind;
using lucent::player_devices::Start;

struct SeatDevice {
  std::string id;
  Kind kind = Kind::gamepad;
  std::optional<unsigned> player;
  bool connected = false;
  /* The controller's own name; empty while it is not connected. */
  std::string name;
  /* The controller's inventory slot, or -1. */
  int pad = -1;
  /* Which set of keys, of a keyboard. */
  unsigned keyboard = 0u;
  /* A key, button or stick of it was used just now. */
  bool in_use = false;
};

class PlayerSeats {
public:
  static constexpr unsigned kPlayers = x2::config::kSettingsPlayers;

  /* Once a frame: what was plugged in or out. The first one puts the saved
     places back. A controller nobody chose a player for is player 1's, if
     player 1 has none. */
  void refresh(const x2::config::Settings &settings);

  /* Controllers first, in the order they were seen. */
  std::vector<SeatDevice> devices();
  std::optional<SeatDevice> device(unsigned player, Kind kind);
  /* The inventory slot and the set of keys each player reads, or -1. */
  std::array<int, kPlayers> pads();
  std::array<int, kPlayers> keyboards();
  /* Bit n: player n holds a device, plugged in or not. */
  std::uint8_t holders();
  /* The device `player` used last is a controller, for the prompts. */
  bool plays_with_pad(unsigned player);

  /* The player's choices: saved, and false with `why` when nothing changed. */
  bool assign(x2::config::Settings &settings, std::string_view id,
              std::optional<unsigned> player, std::string *why);
  /* The next player for the device, nobody included. Stepping on past a
     player leaves the device that player held where it was. */
  bool step(x2::config::Settings &settings, std::string_view id, int direction,
            std::string *why);
  /* The next set of keys for the player, of those nobody else holds. */
  bool step_keyboard(x2::config::Settings &settings, unsigned player,
                     int direction, std::string *why);
  /* The controller with this SDL joystick id. */
  bool take_pad(x2::config::Settings &settings, unsigned player,
                std::uint32_t joystick, std::string *why);
  bool release_pad(x2::config::Settings &settings, unsigned player,
                   std::string *why);
  bool go_on(x2::config::Settings &settings, std::string_view id);
  std::optional<unsigned> join(x2::config::Settings &settings,
                               std::string_view id, std::uint32_t playing);

  /* The control channel's: any slot, a synthetic pad's too, not saved. */
  bool assign_slot(int pad, unsigned player);
  bool clear_pad(unsigned player);

  void used(std::string_view id);
  Start start(std::string_view id, std::uint32_t playing);
  /* The player join() would give the device to. */
  std::optional<unsigned> would_join(std::string_view id,
                                     std::uint32_t playing);

  /* The drawn controls are up (`touched` false) or were touched. */
  void touch(bool touched);
  /* A device of player 1's own is used instead. */
  bool touch_plays();

  void reset();

private:
  using Seats = lucent::player_devices::Seats;
  struct Stepping {
    std::string id;
    Seats before;
    unsigned changes = 0u;
  };

  bool commit(x2::config::Settings &settings, Seats next, std::string *why);
  std::vector<SeatDevice> list() const;
  std::optional<unsigned> player_of(std::string_view id) const;
  bool own_pad_ready() const;

  std::mutex lock_;
  Seats seats_{kPlayers};
  bool restored_ = false;
  std::map<std::string, int> plugged_;
  bool keyboards_plugged_ = false;
  std::map<std::string, std::chrono::steady_clock::time_point, std::less<>>
      last_use_;
  std::optional<Stepping> stepping_;
  unsigned changes_ = 0u;
  bool touch_ = false;
};

PlayerSeats &player_seats();

/* The id of a set of keys. */
std::string keyboard_device_id(unsigned set);

} // namespace x2::input

#endif
