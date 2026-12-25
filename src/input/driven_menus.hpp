#pragma once

#include <atomic>

/* Whether the port is walking the retail menus itself. The player's keys, pads,
   mouse and fingers do not reach the game meanwhile: a press meant for the
   level would choose whatever row the menus are on, New Game included. */
namespace x2::input {

/* The channel name the port's own presses are injected under; the only ones
   delivered while the menus are driven. */
inline constexpr const char *kDrivenMenusChannel = "lan";

namespace detail {
inline std::atomic<bool> g_menus_driven{false};
}

inline void set_menus_driven(bool driven) { detail::g_menus_driven = driven; }
inline bool menus_driven() { return detail::g_menus_driven; }

} // namespace x2::input
