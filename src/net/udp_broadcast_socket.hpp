#ifndef X2_UDP_BROADCAST_SOCKET_HPP
#define X2_UDP_BROADCAST_SOCKET_HPP

/*
 * One non-blocking UDP socket that sends to and hears from the whole LAN on
 * one port.
 *
 * Several processes on one machine may hold the port at once (SO_REUSEADDR),
 * and every one of them hears each broadcast -- two port instances on one
 * desk see each other exactly as two machines would. Datagrams go to every
 * LAN the host is on (lan_broadcast.hpp), as the game's own server query
 * does. With the LAN closed (lan_access.hpp) it sends to friends and hears
 * them, and nothing else on the network.
 *
 * The browser has no UDP: open() refuses there, by name.
 */

#include <lucent/ipv4.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace x2::net {

class FriendRoute;

class BroadcastSocket {
public:
  BroadcastSocket() = default;
  ~BroadcastSocket();
  BroadcastSocket(const BroadcastSocket &) = delete;
  BroadcastSocket &operator=(const BroadcastSocket &) = delete;

  /* Bind `port` on every address. On failure, error() names the step. */
  bool open(uint16_t port);
  bool is_open() const { return open_; }

  /* Friends reached over the internet also hear every broadcast; none leaves
     only the LANs. Not owned. */
  void set_friends(FriendRoute *friends) { friends_ = friends; }

  /* One datagram to every machine on every LAN and every friend. False when
     it left by none. */
  bool broadcast(std::span<const uint8_t> datagram);

  /* One datagram to the machine another came from. */
  bool send(const lucent::net::Endpoint &to, std::span<const uint8_t> datagram);

  struct Received {
    size_t size = 0u;
    /* It came from a friend, not from the LAN. */
    bool from_friend = false;
    /* Where an answer goes. */
    lucent::net::Endpoint from;
  };
  /* The next waiting datagram (copied into `buffer`, truncated to it, with its
     own size), or none when nothing is waiting. A receive error closes nothing
     and is reported through error(). */
  std::optional<Received> receive(std::span<uint8_t> buffer);

  const std::string &error() const { return error_; }

private:
  void fail(const char *step);

  /* The host x2::native::Socket, kept opaque so no socket header reaches
   * callers. */
  std::uintptr_t socket_ = 0u;
  bool open_ = false;
  uint16_t port_ = 0u;
  FriendRoute *friends_ = nullptr;
  std::string error_;
};

} // namespace x2::net

#endif
