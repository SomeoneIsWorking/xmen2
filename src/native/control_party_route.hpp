#ifndef X2_CONTROL_PARTY_ROUTE_HPP
#define X2_CONTROL_PARTY_ROUTE_HPP

#include "platform_socket.h"

#include <string>

namespace x2::control {

/* GET /party: the party's money and each hero's health and energy, read from
   the game's own memory at the guest input poll (no guest call). */
void party_route(x2::native::Socket fd);

/* The same JSON, read now. Only where the guest is between updates: its input
   poll, or the message pump (a bug report). */
std::string party_json();

} // namespace x2::control

#endif
