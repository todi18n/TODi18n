// Constants of the todi18n network protocol shared by the session layer and the host discovery.
#pragma once
#include <cstdint>

namespace net {

// Bumped whenever the wire format changes AND whenever a rule of the simulation changes (both machines step the same World from the same
// inputs, so builds that differ in any rule drift apart: pause conditions, scoring, word choice ...). The session's hello carries it, and so do
// the discovery datagrams: a client only offers hosts that speak its version, and a handshake with another version ends with DIFFERENT VERSION.
// 7: the Mode Select ignores the start press as pause (0.5.1).
constexpr uint16_t kProtocolVersion = 7;

// The session's default port: TCP for the handshake, UDP for the frames and for host discovery (net/discovery.h). A host on another port
// (--net-port) is not found by a search; its clients type the address with the port.
constexpr uint16_t kDefaultPort = 2300;

}  // namespace net
