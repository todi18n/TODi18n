// Thin non-blocking IPv4 socket wrapper (POSIX and Winsock) for the network session layer (src/net/session.h).
// No name resolution (dotted addresses only), so nothing here ever blocks the game thread.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace net {

class Socket {
public:
    Socket() = default;
    ~Socket() { Close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& o) noexcept : h_(o.h_) { o.h_ = kNone; }
    Socket& operator=(Socket&& o) noexcept { if (this != &o) { Close(); h_ = o.h_; o.h_ = kNone; } return *this; }

    static bool Startup();  // Winsock init (no-op elsewhere); idempotent

    bool valid() const { return h_ != kNone; }
    void Close();

    // TCP. Addresses are IPv4 in host byte order (127.0.0.1 = 0x7F000001).
    bool OpenTcpListen(uint16_t port, uint16_t* bound);  // port 0 = any free port
    bool BeginConnect(uint32_t ip, uint16_t port);       // non-blocking
    enum class Conn { Pending, Connected, Failed };
    Conn ConnectState();
    bool Accept(Socket& out, uint32_t* peerIp);          // false: nothing waiting
    int Send(const void* data, size_t n);                // bytes sent, 0 = would block, -1 = error
    int Recv(void* data, size_t n);                      // bytes read, 0 = nothing yet, -1 = closed / error

    // UDP
    bool OpenUdp(uint16_t port, uint16_t* bound);
    bool SetBroadcast();   // allow sends to broadcast addresses
    bool SendTo(uint32_t ip, uint16_t port, const void* data, size_t n);
    int RecvFrom(void* data, size_t n, uint32_t* ip, uint16_t* port);  // datagram size, 0 = none, -1 = error

private:
#ifdef _WIN32
    using Handle = uintptr_t;
    static constexpr Handle kNone = ~Handle(0);
#else
    using Handle = int;
    static constexpr Handle kNone = -1;
#endif
    bool Prepare();  // non-blocking
    Handle h_ = kNone;
};

// Directed broadcast addresses of this machine's up IPv4 interfaces (host byte order), loopback excluded. Empty when they cannot be listed.
std::vector<uint32_t> BroadcastAddresses();

bool ParseAddress(const char* text, uint32_t* ip, uint16_t* port, uint16_t defaultPort);  // "a.b.c.d" or "a.b.c.d:port"

}  // namespace net
