#include "device_start.hpp"

#include "dinput_pad.h"
#include "pad_binding_rows.hpp"
#include "player_input.h"
#include "player_seats.hpp"
#include "popup_question.hpp"
#include "settings_store.h"
#include "x2_log.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

namespace x2::input {
namespace {

namespace question = x2::native::popup_question;
using x2::config::Settings;

constexpr unsigned kPauseRow = 17u;
constexpr unsigned kStateButtons = 48u; /* DIJOYSTATE2's first button. */
constexpr unsigned kKeys = 256u;
/* An axis reads -kAxis..kAxis; a stick at rest stays inside kAtRest. */
constexpr int kAxis = 1000;
constexpr int kAtRest = 200;
constexpr int kPushed = 500;
constexpr std::uint32_t kPovCentred = 0xFFFFFFFFu;
constexpr std::uint32_t kPovDown = 18000u;
/* A and B by their DirectInput numbers. */
constexpr int kAcceptButton = 0;
constexpr int kBackButton = 1;

/* The entries of the question, in its order. */
constexpr int kGoOn = 0;
constexpr int kJoin = 1;
constexpr int kEntries = 3;

struct Answering {
  bool up = true;
  bool down = true;
  bool accept = true;
  bool back = true;
  bool any() const { return up || down || accept || back; }
};

struct PadNow {
  bool start = false;
  bool active = false;
};

unsigned pause_button(const Settings &settings, const SeatDevice &device,
                      bool in_play) {
  const std::uint32_t code = pad_binding_code(
      in_play && device.player ? settings.pad_profile[*device.player]
                               : x2::config::PadProfile{},
      kPauseRow);
  return code < kPadFirstButton ? DINPUT_PAD_BUTTONS : code - kPadFirstButton;
}

PadNow read_pad(int pad, unsigned pause) {
  PadNow now;
  now.start = pause < DINPUT_PAD_BUTTONS &&
              dinput_pad_button_uncounted(pad, static_cast<int>(pause)) != 0;
  now.active = dinput_pad_pov_uncounted(pad) != kPovCentred;
  for (int button = 0; button < DINPUT_PAD_BUTTONS && !now.active; ++button) {
    now.active = dinput_pad_button_uncounted(pad, button) != 0;
  }
  for (int axis = 0; axis < DINPUT_PAD_AXIS_COUNT && !now.active; ++axis) {
    now.active =
        std::abs(dinput_pad_axis_uncounted(pad, axis, -kAxis, kAxis)) > kAtRest;
  }
  return now;
}

Answering pad_answer(int pad) {
  const std::uint32_t pov = dinput_pad_pov_uncounted(pad);
  const int stick =
      dinput_pad_axis_uncounted(pad, DINPUT_PAD_AXIS_Y, -kAxis, kAxis);
  return {.up = pov == 0u || stick < -kPushed,
          .down = pov == kPovDown || stick > kPushed,
          .accept = dinput_pad_button_uncounted(pad, kAcceptButton) != 0,
          .back = dinput_pad_button_uncounted(pad, kBackButton) != 0};
}

class DeviceStart {
public:
  std::uint8_t service(const CPU &cpu, Settings &settings,
                       const DeviceStartFrame &frame) {
    frame_ = frame;
    dinput_pad_refresh_state();
    std::array<PadNow, DINPUT_PAD_MAX> now{};
    for (const SeatDevice &device : player_seats().devices()) {
      if (device.pad < 0) {
        continue;
      }
      const auto pad = static_cast<std::size_t>(device.pad);
      now[pad] =
          read_pad(device.pad, pause_button(settings, device, frame.in_play));
      if (frame.taken || asking_) {
        continue;
      }
      if (now[pad].start && !pads_[pad].start) {
        pressed(settings, device);
      }
      if (now[pad].active && !asking_) {
        player_seats().used(device.id);
      }
    }
    pads_ = now;
    if (asking_) {
      ask(cpu, settings);
    }
    return std::exchange(join_, std::uint8_t{0u});
  }

  void keyboard(Settings &settings, unsigned char *state, unsigned bytes) {
    std::array<unsigned char, kKeys> now{};
    std::memcpy(now.data(), state, std::min(bytes, kKeys));
    const auto before = std::exchange(keys_, now);
    if (!asking_ && !frame_.taken) {
      read_keyboards(settings, before);
    }
    if (asking_) {
      std::memset(state, 0, bytes);
    }
  }

  bool withholds(const Settings &settings, int pad, const unsigned char *state,
                 unsigned bytes) const {
    if (asking_) {
      return true;
    }
    if (pad < 0 || pad >= DINPUT_PAD_MAX || frame_.taken ||
        pads_[static_cast<std::size_t>(pad)].start) {
      return false;
    }
    /* Start went down after this frame's service read the pad: the next one
       decides, before the game sees it. */
    for (const SeatDevice &device : player_seats().devices()) {
      if (device.pad == pad) {
        const unsigned button = pause_button(settings, device, frame_.in_play);
        return button < DINPUT_PAD_BUTTONS && kStateButtons + button < bytes &&
               (state[kStateButtons + button] & 0x80u) != 0u &&
               asks(device).has_value();
      }
    }
    return false;
  }

private:
  enum class Stage : std::uint8_t { Asked, Up, Answered };
  struct Asking {
    std::string id;
    std::string name;
    /* The controller's slot, or -1 for the keyboard. */
    int pad = -1;
    unsigned joins = 0u;
    Stage stage = Stage::Asked;
    Answering held;
  };

  /* The player the device would join as, when its Start is a question. */
  std::optional<unsigned> asks(const SeatDevice &device) const {
    if (!frame_.in_play || !device.connected ||
        player_seats().start(device.id, frame_.playing) != Start::ask) {
      return std::nullopt;
    }
    return player_seats().would_join(device.id, frame_.playing);
  }

  void pressed(Settings &settings, const SeatDevice &device) {
    const Start start = player_seats().start(device.id, frame_.playing);
    if (start == Start::join && device.player) {
      join_ |= static_cast<std::uint8_t>(1u << *device.player);
      return;
    }
    if (const auto joins = asks(device)) {
      asking_ = Asking{.id = device.id,
                       .name = device.kind == Kind::gamepad ? device.name
                                                            : "Keyboard",
                       .pad = device.pad,
                       .joins = *joins,
                       .stage = Stage::Asked,
                       .held = {}};
      return;
    }
    /* Outside a level there is nothing to join; a controller takes the place
       of one that is not here. */
    if (start == Start::ask && !device.player && device.pad >= 0) {
      const auto first = player_seats().device(0, Kind::gamepad);
      if (!first || !first->connected) {
        player_seats().go_on(settings, device.id);
      }
    }
  }

  void read_keyboards(Settings &settings,
                      const std::array<unsigned char, kKeys> &before) {
    std::vector<SeatDevice> held;
    std::vector<SeatDevice> all = player_seats().devices();
    std::erase_if(all, [](const SeatDevice &device) {
      return device.kind != Kind::keyboard;
    });
    std::copy_if(all.begin(), all.end(), std::back_inserter(held),
                 [](const SeatDevice &device) { return !!device.player; });
    /* The first set stands for a keyboard that plays for nobody. */
    if (held.empty() && !all.empty()) {
      held.push_back(all.front());
    }
    const auto down = [](const std::array<unsigned char, kKeys> &keys,
                         std::uint32_t key) {
      return key != 0u && key < kKeys && (keys[key] & 0x80u) != 0u;
    };
    for (const SeatDevice &device : held) {
      const std::uint32_t pause =
          player_input_key(settings, device.keyboard, kPauseRow);
      /* One key that is Start for two players is nobody's. */
      const bool shared =
          std::any_of(held.begin(), held.end(), [&](const SeatDevice &other) {
            return other.id != device.id &&
                   player_input_key(settings, other.keyboard, kPauseRow) ==
                       pause;
          });
      if (down(keys_, pause) && !down(before, pause) && !shared) {
        pressed(settings, device);
      }
      if (asking_) {
        return;
      }
      for (unsigned row = 0; row < x2::config::kSettingsRows; ++row) {
        if (down(keys_, player_input_key(settings, device.keyboard, row))) {
          player_seats().used(device.id);
          break;
        }
      }
    }
  }

  Answering keyboard_answer() const {
    const auto down = [this](std::initializer_list<unsigned> keys) {
      return std::any_of(keys.begin(), keys.end(), [this](unsigned key) {
        return (keys_[key] & 0x80u) != 0u;
      });
    };
    return {.up = down({0xC8u, 0x11u}),            /* Up, W */
            .down = down({0xD0u, 0x1Fu}),          /* Down, S */
            .accept = down({0x1Cu, 0x9Cu, 0x39u}), /* Enters, Space */
            .back = down({0x01u})};                /* Escape */
  }

  void ask(const CPU &cpu, Settings &settings) {
    Asking &asking = *asking_;
    const std::string player = std::to_string(asking.joins + 1u);
    if (asking.stage == Stage::Asked) {
      const std::array<std::string, kEntries> entries{
          "Go on as Player 1", "Join as Player " + player, "Cancel"};
      if (!question::open(cpu, asking.name + ": who plays with it?", entries)) {
        asking_.reset();
        return;
      }
      asking.stage = Stage::Up;
      x2_log_info("DEVICES: %s asks whether to go on as player 1 or join as "
                  "player %s.\n",
                  asking.name.c_str(), player.c_str());
    }
    if (asking.pad >= 0 &&
        dinput_pad_for_persistent_id(asking.id.c_str()) != asking.pad) {
      if (asking.stage == Stage::Up) {
        question::close(cpu);
      }
      asking_.reset();
      return;
    }
    const Answering now =
        asking.pad >= 0 ? pad_answer(asking.pad) : keyboard_answer();
    const Answering was = std::exchange(asking.held, now);
    if (asking.stage == Stage::Answered) {
      if (!now.any()) {
        asking_.reset();
      }
      return;
    }
    if (!question::any_up(cpu)) { /* A tap or a click chose. */
      answer(settings, question::chosen());
      return;
    }
    const int lit = question::selected(cpu);
    if (now.up && !was.up) {
      question::focus(cpu, (lit + kEntries - 1) % kEntries);
    } else if (now.down && !was.down) {
      question::focus(cpu, (lit + 1) % kEntries);
    } else if (now.accept && !was.accept) {
      question::close(cpu);
      answer(settings, lit);
    } else if (now.back && !was.back) {
      question::close(cpu);
      answer(settings, kEntries - 1);
    }
  }

  void answer(Settings &settings, int entry) {
    asking_->stage = Stage::Answered;
    if (entry == kGoOn) {
      player_seats().go_on(settings, asking_->id);
      x2_log_info("DEVICES: %s goes on as player 1.\n", asking_->name.c_str());
    } else if (entry == kJoin) {
      if (const auto player =
              player_seats().join(settings, asking_->id, frame_.playing)) {
        join_ |= static_cast<std::uint8_t>(1u << *player);
        x2_log_info("DEVICES: %s joins as player %u.\n", asking_->name.c_str(),
                    *player + 1u);
      }
    }
  }

  DeviceStartFrame frame_;
  std::array<PadNow, DINPUT_PAD_MAX> pads_{};
  std::array<unsigned char, kKeys> keys_{};
  std::uint8_t join_ = 0u;
  std::optional<Asking> asking_;
};

DeviceStart g_start;

} // namespace

std::uint8_t device_start_service(const CPU &cpu, Settings &settings,
                                  const DeviceStartFrame &frame) {
  return g_start.service(cpu, settings, frame);
}

void device_start_keyboard(unsigned char *state, unsigned bytes) {
  if (state != nullptr) {
    g_start.keyboard(*x2::config::settings_store(), state, bytes);
  }
}

bool device_start_withholds(int pad, const unsigned char *state,
                            unsigned bytes) {
  return state != nullptr &&
         g_start.withholds(*x2::config::settings_store(), pad, state, bytes);
}

} // namespace x2::input
