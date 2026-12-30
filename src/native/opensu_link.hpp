#ifndef X2_OPENSU_LINK_HPP
#define X2_OPENSU_LINK_HPP

/* openSU hosts, joins and leaves games with friends over a socket of its own
   (plan 278; openSU docs/design/port-sdk.md): this port's side of it, on
   openSU's port SDK. Started without openSU, and on systems it is not made
   for, both do nothing. */
namespace x2::native {

/* Before the guest starts, with the settings read: takes a game openSU
   started the port for. */
void opensu_link_begin();
/* The guest's input thread, once per poll. */
void opensu_link_poll();

} // namespace x2::native

#endif
