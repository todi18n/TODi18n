// Finding a host on the local network (docs/NETWORK.md, "Finding a host").
// A client broadcasts a probe ("TODQ", its protocol version) to the session's UDP port; a host that waits for a player answers the sender with
// ("TODR", its protocol version, its TCP port). The client offers the hosts whose version equals its own, at the datagram's source address.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "net/protocol.h"
#include "net/socket.h"

namespace net {

// Host side: a host that waits for a joiner calls this every frame on its UDP socket (the one that later carries the frames, port 2300 by
// default) and answers the probes that arrived, announcing its TCP session port. Once someone has connected the host stops calling it, so a
// busy host answers nobody. Non-blocking.
void AnswerProbes(Socket& udp, uint16_t sessionPort);

struct FoundHost {
    uint32_t ip = 0;       // host byte order
    uint16_t port = 0;     // the host's session (TCP) port
    std::string Address() const;   // "a.b.c.d", with ":port" unless it is the default port
};

// Client side: Start(), then Poll() every frame until it returns false.
class Finder {
public:
    struct Options {
        uint16_t port = kDefaultPort;   // the host's UDP port
        uint16_t version = kProtocolVersion;
        int windowMs = 1500;     // how long to look when nobody answers
        int settleMs = 300;      // after the first answer, how long to wait for other hosts
        int repeatMs = 250;      // probes are repeated: broadcasts get lost on Wi-Fi
        bool loopback = true;    // also probe 127.0.0.1 (a host on this machine)
    };
    bool Start(const Options& o);
    bool Start() { return Start(Options()); }
    bool Poll();                                 // true while still searching
    void Cancel() { s_.Close(); searching_ = false; }
    const std::vector<FoundHost>& hosts() const { return hosts_; }   // in the order they answered; same version only

private:
    void Probe();
    Socket s_;
    Options o_;
    std::vector<uint32_t> targets_;
    std::vector<FoundHost> hosts_;
    bool searching_ = false;
    int64_t start_ = 0, lastProbe_ = 0, firstAnswer_ = 0;
};

}  // namespace net
