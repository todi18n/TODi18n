#include "net/socket.h"

#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace net {
namespace {

#ifdef _WIN32
int LastError() { return WSAGetLastError(); }
bool WouldBlock(int e) { return e == WSAEWOULDBLOCK; }
bool InProgress(int e) { return e == WSAEWOULDBLOCK; }
#else
int LastError() { return errno; }
bool WouldBlock(int e) { return e == EWOULDBLOCK || e == EAGAIN || e == EINTR; }
bool InProgress(int e) { return e == EINPROGRESS || e == EINTR; }
#endif

sockaddr_in Addr(uint32_t ip, uint16_t port) {
    sockaddr_in a;
    std::memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    return a;
}

}  // namespace

bool Socket::Startup() {
#ifdef _WIN32
    static bool done = false;
    if (done) return true;
    WSADATA d;
    if (WSAStartup(MAKEWORD(2, 2), &d) != 0) return false;
    done = true;
#endif
    return true;
}

void Socket::Close() {
    if (h_ == kNone) return;
#ifdef _WIN32
    closesocket(h_);
#else
    close(h_);
#endif
    h_ = kNone;
}

bool Socket::Prepare() {
#ifdef _WIN32
    u_long on = 1;
    return ioctlsocket(h_, FIONBIO, &on) == 0;
#else
    const int fl = fcntl(h_, F_GETFL, 0);
    return fl >= 0 && fcntl(h_, F_SETFL, fl | O_NONBLOCK) == 0;
#endif
}

static bool Bound(int h, uint16_t* bound) {
    if (!bound) return true;
    sockaddr_in a;
    socklen_t n = sizeof a;
    if (getsockname(h, reinterpret_cast<sockaddr*>(&a), &n) != 0) return false;
    *bound = ntohs(a.sin_port);
    return true;
}

bool Socket::OpenTcpListen(uint16_t port, uint16_t* bound) {
    Close();
    if (!Startup()) return false;
    h_ = static_cast<Handle>(::socket(AF_INET, SOCK_STREAM, 0));
    if (h_ == kNone) return false;
#ifndef _WIN32
    const int one = 1;  // quick restart of a host; on Windows SO_REUSEADDR would let another process share the port
    setsockopt(h_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
#endif
    const sockaddr_in a = Addr(INADDR_ANY, port);
    if (bind(h_, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || listen(h_, 1) != 0 || !Prepare() ||
        !Bound(static_cast<int>(h_), bound)) { Close(); return false; }
    return true;
}

bool Socket::BeginConnect(uint32_t ip, uint16_t port) {
    Close();
    if (!Startup()) return false;
    h_ = static_cast<Handle>(::socket(AF_INET, SOCK_STREAM, 0));
    if (h_ == kNone) return false;
    if (!Prepare()) { Close(); return false; }
    const int one = 1;  // small packets, no Nagle delay
    setsockopt(h_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
    const sockaddr_in a = Addr(ip, port);
    if (connect(h_, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 && !InProgress(LastError())) { Close(); return false; }
    return true;
}

Socket::Conn Socket::ConnectState() {
    if (h_ == kNone) return Conn::Failed;
    fd_set w, e;
    FD_ZERO(&w);
    FD_ZERO(&e);
    FD_SET(h_, &w);
    FD_SET(h_, &e);
    timeval tv = {0, 0};
    const int r = select(static_cast<int>(h_) + 1, nullptr, &w, &e, &tv);
    if (r < 0) return Conn::Failed;
    if (r == 0) return Conn::Pending;
    int err = 0;
    socklen_t n = sizeof err;
    if (getsockopt(h_, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &n) != 0 || err != 0 || FD_ISSET(h_, &e)) return Conn::Failed;
    return FD_ISSET(h_, &w) ? Conn::Connected : Conn::Pending;
}

bool Socket::Accept(Socket& out, uint32_t* peerIp) {
    if (h_ == kNone) return false;
    sockaddr_in a;
    socklen_t n = sizeof a;
    const Handle c = static_cast<Handle>(::accept(h_, reinterpret_cast<sockaddr*>(&a), &n));
    if (c == kNone) return false;
    out.Close();
    out.h_ = c;
    if (!out.Prepare()) { out.Close(); return false; }
    const int one = 1;
    setsockopt(out.h_, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof one);
    if (peerIp) *peerIp = ntohl(a.sin_addr.s_addr);
    return true;
}

int Socket::Send(const void* data, size_t n) {
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    const int r = static_cast<int>(::send(h_, static_cast<const char*>(data), static_cast<int>(n), flags));
    if (r >= 0) return r;
    return WouldBlock(LastError()) ? 0 : -1;
}

int Socket::Recv(void* data, size_t n) {
    const int r = static_cast<int>(::recv(h_, static_cast<char*>(data), static_cast<int>(n), 0));
    if (r > 0) return r;
    if (r == 0) return -1;  // orderly close
    return WouldBlock(LastError()) ? 0 : -1;
}

bool Socket::OpenUdp(uint16_t port, uint16_t* bound) {
    Close();
    if (!Startup()) return false;
    h_ = static_cast<Handle>(::socket(AF_INET, SOCK_DGRAM, 0));
    if (h_ == kNone) return false;
#ifdef _WIN32
    DWORD ret = 0;
    BOOL off = FALSE;  // an ICMP "port unreachable" must not make the next recvfrom fail
    WSAIoctl(h_, SIO_UDP_CONNRESET, &off, sizeof off, nullptr, 0, &ret, nullptr, nullptr);
#endif
    const sockaddr_in a = Addr(INADDR_ANY, port);
    if (bind(h_, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || !Prepare() || !Bound(static_cast<int>(h_), bound)) { Close(); return false; }
    return true;
}

bool Socket::SetBroadcast() {
    const int one = 1;
    return setsockopt(h_, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&one), sizeof one) == 0;
}

bool Socket::SendTo(uint32_t ip, uint16_t port, const void* data, size_t n) {
    const sockaddr_in a = Addr(ip, port);
    return ::sendto(h_, static_cast<const char*>(data), static_cast<int>(n), 0, reinterpret_cast<const sockaddr*>(&a), sizeof a) == static_cast<int>(n);
}

int Socket::RecvFrom(void* data, size_t n, uint32_t* ip, uint16_t* port) {
    sockaddr_in a;
    socklen_t al = sizeof a;
    const int r = static_cast<int>(::recvfrom(h_, static_cast<char*>(data), static_cast<int>(n), 0, reinterpret_cast<sockaddr*>(&a), &al));
    if (r < 0) return WouldBlock(LastError()) ? 0 : -1;
    if (ip) *ip = ntohl(a.sin_addr.s_addr);
    if (port) *port = ntohs(a.sin_port);
    return r;
}

std::vector<uint32_t> BroadcastAddresses() {
    std::vector<uint32_t> out;
#ifdef _WIN32
    if (!Socket::Startup()) return out;
    const SOCKET s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return out;
    INTERFACE_INFO info[32];
    DWORD n = 0;
    if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, nullptr, 0, info, sizeof info, &n, nullptr, nullptr) == 0) {
        for (DWORD i = 0; i < n / sizeof(INTERFACE_INFO); ++i) {
            const INTERFACE_INFO& f = info[i];
            if (!(f.iiFlags & IFF_UP) || (f.iiFlags & IFF_LOOPBACK) || !(f.iiFlags & IFF_BROADCAST) || f.iiAddress.Address.sa_family != AF_INET) continue;
            const uint32_t ip = ntohl(f.iiAddress.AddressIn.sin_addr.s_addr), mask = ntohl(f.iiNetmask.AddressIn.sin_addr.s_addr);
            if (mask) out.push_back(ip | ~mask);
        }
    }
    closesocket(s);
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return out;
    for (const ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr || !a->ifa_netmask || a->ifa_addr->sa_family != AF_INET) continue;
        if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK) || !(a->ifa_flags & IFF_BROADCAST)) continue;
        const uint32_t ip = ntohl(reinterpret_cast<const sockaddr_in*>(a->ifa_addr)->sin_addr.s_addr);
        const uint32_t mask = ntohl(reinterpret_cast<const sockaddr_in*>(a->ifa_netmask)->sin_addr.s_addr);
        if (mask) out.push_back(ip | ~mask);
    }
    freeifaddrs(list);
#endif
    return out;
}

bool ParseAddress(const char* text, uint32_t* ip, uint16_t* port, uint16_t defaultPort) {
    if (!text) return false;
    char host[32];
    size_t n = 0;
    while (text[n] && text[n] != ':') { if (n + 1 >= sizeof host) return false; host[n] = text[n]; ++n; }
    host[n] = 0;
    unsigned long p = defaultPort;
    if (text[n] == ':') {
        char* end = nullptr;
        p = std::strtoul(text + n + 1, &end, 10);
        if (end == text + n + 1 || *end || p == 0 || p > 65535) return false;
    }
    in_addr a;
    if (inet_pton(AF_INET, host, &a) != 1) return false;
    *ip = ntohl(a.s_addr);
    *port = static_cast<uint16_t>(p);
    return true;
}

}  // namespace net
