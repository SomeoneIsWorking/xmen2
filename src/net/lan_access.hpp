#pragma once

#include <atomic>
#include <cstdint>

namespace x2::net {

// Whether the game listens to the network this machine is on (the player's
// "LAN Games" setting). Closed until the setting is read. Closed, only this
// machine is heard: a friend joined by code arrives from its loopback proxy
// (friend_route.hpp), sealed under that friend's keys.
inline std::atomic<bool> g_lan_open{false};

inline void lan_set_open(bool open) { g_lan_open = open; }
inline bool lan_open() { return g_lan_open; }

// Whether a datagram from this address, in network byte order, is the game's to
// see. Its first byte in memory is the address's first number.
inline bool lan_hears(std::uint32_t source) {
  constexpr unsigned char kLoopbackNet = 127;
  return lan_open() ||
         *reinterpret_cast<const unsigned char *>(&source) == kLoopbackNet;
}

} // namespace x2::net
