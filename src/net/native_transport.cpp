#include "net/native_transport.h"

#include <chrono>

#include "net/discovery.h"
#include "net/socket.h"

namespace net {

struct NativeTransport::Impl {
    NativeOptions opt;
    Status status = Status::Idle;
    bool host = false;
    Socket listen, tcp, udp;
    uint16_t tcpPort = 0, udpPort = 0, peerUdpPort = 0, joinPort = 0;
    uint32_t peerIp = 0;
    bool connected = false, sentPort = false;
    std::vector<uint8_t> in;
    int64_t since = 0;

    static int64_t Now() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
    void Fail() {
        listen.Close();
        tcp.Close();
        udp.Close();
        status = Status::Failed;
    }
    bool Send(const std::vector<uint8_t>& msg) {
        std::vector<uint8_t> b;
        b.push_back(static_cast<uint8_t>(msg.size()));
        b.push_back(static_cast<uint8_t>(msg.size() >> 8));
        b.insert(b.end(), msg.begin(), msg.end());
        size_t off = 0;  // messages are small; a full socket buffer means a dead peer
        while (off < b.size()) {
            const int r = tcp.Send(b.data() + off, b.size() - off);
            if (r <= 0) return false;
            off += static_cast<size_t>(r);
        }
        return true;
    }
    int Recv(std::vector<uint8_t>& msg) {
        uint8_t buf[512];
        int closed = 0;
        for (;;) {
            const int r = tcp.Recv(buf, sizeof buf);
            if (r < 0) { closed = 1; break; }
            if (r == 0) break;
            in.insert(in.end(), buf, buf + r);
            if (in.size() > 65536) return -1;
        }
        if (in.size() >= 2) {
            const size_t n = static_cast<size_t>(in[0] | in[1] << 8);
            if (n > 4000) return -1;
            if (in.size() >= 2 + n) {
                msg.assign(in.begin() + 2, in.begin() + 2 + n);
                in.erase(in.begin(), in.begin() + 2 + n);
                return 1;
            }
        }
        return closed ? -1 : 0;
    }
    bool SendPort() {
        sentPort = true;
        return Send({static_cast<uint8_t>(udpPort), static_cast<uint8_t>(udpPort >> 8)});
    }
};

NativeTransport::NativeTransport(const NativeOptions& o) : p_(new Impl) { p_->opt = o; }
NativeTransport::~NativeTransport() { Close(); }

uint16_t NativeTransport::LocalPort() const { return p_->tcpPort; }
uint16_t NativeTransport::LocalUdpPort() const { return p_->udpPort; }

bool NativeTransport::Host() {
    Close();
    Impl& s = *p_;
    s.host = true;
    if (!s.listen.OpenTcpListen(s.opt.port, &s.tcpPort) || !s.udp.OpenUdp(s.opt.port ? s.tcpPort : 0, &s.udpPort)) { s.Fail(); return false; }
    s.status = Status::Pending;
    s.since = Impl::Now();
    return true;
}

bool NativeTransport::Join(const std::string& address) {
    Close();
    Impl& s = *p_;
    s.host = false;
    uint16_t port = 0;
    if (!ParseAddress(address.c_str(), &s.peerIp, &port, kDefaultPort)) { s.Fail(); return false; }
    if (!s.tcp.BeginConnect(s.peerIp, port) || !s.udp.OpenUdp(0, &s.udpPort)) { s.Fail(); return false; }
    s.status = Status::Pending;
    s.since = Impl::Now();
    return true;
}

Transport::Status NativeTransport::Poll() {
    Impl& s = *p_;
    if (s.status != Status::Pending) return s.status;
    // a host listens until someone connects (or the player cancels); the time-out covers the connect and the port exchange
    if (!(s.host && !s.connected) && Impl::Now() - s.since > s.opt.connectTimeoutMs) { s.Fail(); return s.status; }
    if (!s.connected) {
        if (s.host) {
            if (s.opt.answerProbes) AnswerProbes(s.udp, s.tcpPort);   // the UDP socket is idle until the session is up: it answers searching clients first
            if (!s.listen.Accept(s.tcp, &s.peerIp)) return s.status;
            s.listen.Close();  // one peer only: later connects are refused
            s.since = Impl::Now();
        } else {
            const Socket::Conn c = s.tcp.ConnectState();
            if (c == Socket::Conn::Failed) { s.Fail(); return s.status; }
            if (c == Socket::Conn::Pending) return s.status;
        }
        s.connected = true;
    }
    if (!s.sentPort && !s.SendPort()) { s.Fail(); return s.status; }
    std::vector<uint8_t> m;
    const int r = s.Recv(m);
    if (r < 0 || (r > 0 && m.size() != 2)) { s.Fail(); return s.status; }
    if (r > 0) {
        s.peerUdpPort = static_cast<uint16_t>(m[0] | m[1] << 8);
        s.status = Status::Ready;
    }
    return s.status;
}

bool NativeTransport::SendReliable(const std::vector<uint8_t>& msg) { return p_->status == Status::Ready && msg.size() <= 4000 && p_->Send(msg); }

int NativeTransport::RecvReliable(std::vector<uint8_t>& msg) { return p_->status == Status::Ready ? p_->Recv(msg) : -1; }

bool NativeTransport::SendDatagram(const uint8_t* data, size_t n) {
    return p_->status == Status::Ready && n <= 512 && p_->udp.SendTo(p_->peerIp, p_->peerUdpPort, data, n);
}

int NativeTransport::RecvDatagram(uint8_t* buf, size_t cap) {
    Impl& s = *p_;
    if (s.status != Status::Ready) return -1;
    for (int guard = 0; guard < 64; ++guard) {  // skip strangers' datagrams
        uint32_t ip = 0;
        uint16_t port = 0;
        const int n = s.udp.RecvFrom(buf, cap, &ip, &port);
        if (n <= 0) return n;
        if (ip == s.peerIp) {
            // A NAT (the Android emulator, a home router) rewrites the peer's source port, so the port it announced over TCP is not the one
            // its datagrams come from and our replies to the announced port go nowhere. Answer the port the datagrams actually come from.
            // Without a NAT the two are the same and nothing changes.
            s.peerUdpPort = port;
            return n;
        }
    }
    return 0;
}

void NativeTransport::Close() {
    Impl& s = *p_;
    s.listen.Close();
    s.tcp.Close();
    s.udp.Close();
    s.in.clear();
    s.connected = s.sentPort = false;
    s.status = Status::Idle;
}

}  // namespace net
