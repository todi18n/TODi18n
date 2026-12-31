// src/net session layer over loopback: handshake, settings, lock-step exchange (also with lost datagrams), time-out, disconnect, one client only.
#include "net/discovery.h"
#include "net/memory_transport.h"
#include "net/native_transport.h"
#include "net/session.h"
#include "net/socket.h"

#include <chrono>
#include <cstdio>
#include <thread>

using namespace net;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_failed = 1; } } while (0)

static bool g_autoAccept = true;   // a client that reviews the host's settings goes ahead at once
static void Sleep1() { std::this_thread::sleep_for(std::chrono::milliseconds(1)); }

template <class F> static bool Until(Session& a, Session& b, int ms, F done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) {
        a.Poll();
        b.Poll();
        if (g_autoAccept) { if (a.reviewing()) a.Accept(); if (b.reviewing()) b.Accept(); }
        a.Poll();
        b.Poll();
        if (done()) return true;
        Sleep1();
    }
    return false;
}

static FrameInput Make(int who, uint32_t f) {
    FrameInput in;
    in.held = f * 7 + who;
    in.pressed = (f & 1) ? 0x08u << (16 * who) : 0;
    in.typingMods = who ? 0x20 : 0x02;
    in.typingItems = f % 5 == 0 ? 1 : 0;
    in.typingCancel = f % 11 == 0;
    if (f % 3 == 0) in.typingText = std::string(1 + f % 4, char('a' + who + int(f % 20)));
    if (f % 7 == 0) in.pauseKeys = std::string(1 + f % 3, char(1 + who));
    return in;
}

// Native sockets over loopback; the host listens on a free port.
struct Native {
    NativeTransport* ht = nullptr;
    std::unique_ptr<Session> host, client;
    Native(const Options& o = Options()) {
        NativeOptions no;
        no.port = 0;
        auto h = std::unique_ptr<NativeTransport>(new NativeTransport(no));
        ht = h.get();
        host.reset(new Session(std::move(h), o));
        client.reset(new Session(std::unique_ptr<Transport>(new NativeTransport()), o));
    }
    std::string Address() const { return "127.0.0.1:" + std::to_string(ht->LocalPort()); }
};

static bool Connect(Session& host, Session& client, const Settings& s, const std::string& address) {
    if (!host.Host(s)) return false;
    if (!client.Join(address)) return false;
    return Until(host, client, 5000, [&] { return host.ready() && client.ready(); });
}

// Runs `frames` frames on both sessions in one thread; each gets whatever the other submitted.
static bool Run(Session& h, Session& c, uint32_t frames, int stepLimitMs, bool slowOne = false) {
    for (uint32_t f = 0; f < frames; ++f) {
        const FrameInput lh = Make(0, f), lc = Make(1, f);
        FrameInput ph, pc;
        bool dh = false, dc = false;
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(stepLimitMs);
        const auto lagUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(slowOne && f % 17 == 0 ? 20 : 0);
        while (!(dh && dc)) {
            h.Poll();  // a finished side still answers resend requests
            c.Poll();
            if (!dh) { const auto s = h.Exchange(lh, ph); if (s == Session::Step::Ready) dh = true; else if (s == Session::Step::Failed) return false; }
            if (!dc && std::chrono::steady_clock::now() >= lagUntil) { const auto s = c.Exchange(lc, pc); if (s == Session::Step::Ready) dc = true; else if (s == Session::Step::Failed) return false; }
            if (std::chrono::steady_clock::now() > end) { std::printf("  stuck at frame %u\n", f); return false; }
            if (!(dh && dc)) Sleep1();
        }
        const uint32_t d = h.inputDelay();   // the peer's input of frame f - delay
        if (!(ph == (f >= d ? Make(1, f - d) : FrameInput{})) || !(pc == (f >= d ? Make(0, f - d) : FrameInput{}))) { std::printf("  wrong input at frame %u\n", f); return false; }
    }
    return true;
}

int main() {
    {  // wire format
        FrameInput a = Make(1, 9), b;
        a.typingText = std::string(255, 'x');
        const auto v = EncodeInput(a);
        CHECK(DecodeInput(v.data(), v.size(), b) && a == b);
        CHECK(!DecodeInput(v.data(), v.size() - 1, b));
        CHECK(!DecodeInput(v.data(), 5, b));
        FrameInput e;
        const auto ve = EncodeInput(e);
        CHECK(ve.size() == 13 && DecodeInput(ve.data(), ve.size(), b) && e == b);
    }
    {  // address parsing
        uint32_t ip; uint16_t p;
        CHECK(ParseAddress("192.0.2.21", &ip, &p, 2300) && ip == 0xC0000215 && p == 2300);
        CHECK(ParseAddress("10.0.0.1:99", &ip, &p, 2300) && ip == 0x0A000001 && p == 99);
        CHECK(!ParseAddress("", &ip, &p, 2300));
        CHECK(!ParseAddress("1.2.3", &ip, &p, 2300));
        CHECK(!ParseAddress("1.2.3.4:0", &ip, &p, 2300));
        CHECK(!ParseAddress("1.2.3.4:x", &ip, &p, 2300));
        CHECK(!ParseAddress("localhost", &ip, &p, 2300));
    }
    {  // host discovery: a waiting host answers a probe of the same version only, and not once someone has connected
        NativeOptions no;
        no.port = 0;
        NativeTransport host(no);
        CHECK(host.Host());
        Finder::Options fo;
        fo.port = host.LocalUdpPort();   // a free port, not 2300: a game on this machine must not interfere
        fo.windowMs = 600;
        Finder f;
        CHECK(f.Start(fo));
        while (f.Poll()) { host.Poll(); Sleep1(); }
        // the broadcasts reach this machine too, so the same host may also answer from its LAN address: look for the loopback one
        bool loop = false;
        for (const FoundHost& h : f.hosts()) {
            CHECK(h.port == host.LocalPort());
            if (h.ip == 0x7F000001u) { loop = true; CHECK(h.Address() == "127.0.0.1:" + std::to_string(host.LocalPort())); }
        }
        CHECK(loop);
        FoundHost d;
        d.ip = 0xC0A80101u; d.port = kDefaultPort;
        CHECK(d.Address() == "192.168.1.1");
        Finder g;   // another protocol version finds nothing
        fo.version = kProtocolVersion + 1;
        CHECK(g.Start(fo));
        while (g.Poll()) { host.Poll(); Sleep1(); }
        CHECK(g.hosts().empty());
        // connected: the host is busy
        NativeTransport peer;
        CHECK(peer.Join("127.0.0.1:" + std::to_string(host.LocalPort())));
        for (int i = 0; i < 2000 && host.Poll() != Transport::Status::Ready; ++i) { peer.Poll(); Sleep1(); }
        fo.version = kProtocolVersion;
        Finder h;
        CHECK(h.Start(fo));
        while (h.Poll()) Sleep1();
        CHECK(h.hosts().empty());
    }
    {  // native sockets: handshake, settings, 600 frames
        Native n;
        Session &h = *n.host, &c = *n.client;
        Settings s; s.seedCounter = 0xDEADBEEF; s.life = 4; s.difficulty = 1; s.cont = 0xFF; s.wordSize = 1; s.language = "de";
        for (int i = 0; i < 300000; ++i) s.dictionary += char('a' + i % 26);   // the native TCP path over many chunks
        CHECK(h.Host(s));
        CHECK(c.Join(n.Address()));
        CHECK(Until(h, c, 5000, [&] { return h.ready() && c.ready(); }));
        CHECK(c.settings().seedCounter == 0xDEADBEEF && c.settings().life == 4 && c.settings().difficulty == 1 && c.settings().cont == 0xFF && c.settings().wordSize == 1 && c.settings().language == "de" && c.settings().dictionary == s.dictionary);
        CHECK(h.localSlot() == 0 && c.localSlot() == 1);
        CHECK(h.inputDelay() == c.inputDelay() && h.inputDelay() == 2 && h.rttMs() >= 0 && c.rttMs() == -1);   // loopback: the LAN delay
        CHECK(Run(h, c, 600, 2000));
        CHECK(h.frame() == 600 && c.frame() == 600);
        c.Close();  // the host notices
        {   // the host's loop keeps exchanging: the input the client had sent is used up (at most the input delay), then the failure
            FrameInput pi;
            uint32_t extra = 0;
            for (Session::Step st = Session::Step::Ready; st == Session::Step::Ready && extra < 20; ++extra) st = h.Exchange(Make(0, 600 + extra), pi);
            CHECK(h.failed() && extra <= h.inputDelay() + 1);
        }
        CHECK(h.error() == "PLAYER DISCONNECTED.");
    }
    {  // native sockets, only one client: a second connection is refused once the first has joined
        Native n;
        CHECK(n.host->Host(Settings()));
        CHECK(n.client->Join(n.Address()));
        CHECK(Until(*n.host, *n.client, 5000, [&] { return n.host->ready() && n.client->ready(); }));
        Session c2(std::unique_ptr<Transport>(new NativeTransport()));
        CHECK(c2.Join(n.Address()));
        CHECK(Until(c2, c2, 2000, [&] { return c2.failed(); }));
        CHECK(n.host->ready());
    }
    {  // lost datagrams (30%): resend requests recover every frame
        Options o; o.resendMs = 5;
        MemoryOptions mo; mo.dropPercent = 30;
        auto p = MakeMemoryPair(mo);
        Session h(std::move(p.first), o), c(std::move(p.second), o);
        CHECK(Connect(h, c, Settings(), ""));
        CHECK(Run(h, c, 400, 5000));
    }
    {  // the same over real UDP: loopback does not lose packets, but the exchange must work with a resend interval of 5 ms too
        Options o; o.resendMs = 5;
        Native n(o);
        CHECK(n.host->Host(Settings()));  // the port is known only once listening
        CHECK(n.client->Join(n.Address()));
        CHECK(Until(*n.host, *n.client, 5000, [&] { return n.host->ready() && n.client->ready(); }));
        CHECK(Run(*n.host, *n.client, 200, 5000));
    }
    {  // one side lags behind: its peer waits, nothing is lost or reordered
        Options o; o.resendMs = 5;
        auto p = MakeMemoryPair();
        Session h(std::move(p.first), o), c(std::move(p.second), o);
        CHECK(Connect(h, c, Settings(), ""));
        CHECK(Run(h, c, 200, 5000, true));
    }
    {  // the host's dictionary edits travel with the settings; the client reviews them before the game starts
        auto p = MakeMemoryPair();
        Session h(std::move(p.first)), c(std::move(p.second));
        Settings s; s.language = "de";
        for (int i = 0; i < 30000; ++i) s.dictionary += char('a' + i % 26);   // several chunks
        g_autoAccept = false;
        CHECK(h.Host(s));
        CHECK(c.Join(""));
        CHECK(Until(h, c, 5000, [&] { return c.reviewing(); }));
        CHECK(c.settings().dictionary == s.dictionary && c.settings().language == "de");
        CHECK(!h.ready() && !c.ready());
        for (int i = 0; i < 50; ++i) { h.Poll(); c.Poll(); Sleep1(); }
        CHECK(!h.ready() && !h.failed());   // the host waits for the player as long as it takes
        CHECK(c.Accept());
        CHECK(Until(h, c, 2000, [&] { return h.ready() && c.ready(); }));
        g_autoAccept = true;
        CHECK(Run(h, c, 20, 1000));
    }
    {  // a client that declines: the host sees the connection close
        auto p = MakeMemoryPair();
        Session h(std::move(p.first)), c(std::move(p.second));
        Settings s; s.dictionary = "{}";
        g_autoAccept = false;
        CHECK(h.Host(s));
        CHECK(c.Join(""));
        CHECK(Until(h, c, 5000, [&] { return c.reviewing(); }));
        c.Close();
        CHECK(Until(h, c, 2000, [&] { return h.failed(); }));
        g_autoAccept = true;
    }
    {  // the delay: negotiated from the measured round trip, or fixed by the host's option; the rule
        CHECK(Session::DelayForRtt(0) == 2 && Session::DelayForRtt(1) == 2 && Session::DelayForRtt(20) == 3 && Session::DelayForRtt(60) == 4 &&
              Session::DelayForRtt(120) == 6 && Session::DelayForRtt(5000) == Session::kMaxDelay);
        Options o; o.delayFrames = 5;
        auto p = MakeMemoryPair();
        Session h(std::move(p.first), o), c(std::move(p.second));
        CHECK(Connect(h, c, Settings(), ""));
        CHECK(h.inputDelay() == 5 && c.inputDelay() == 5);
        CHECK(Run(h, c, 50, 1000));
        CHECK(h.waitedFrames() <= 50);
    }
    {  // silent peer: three time-outs, then the failure text
        Options o; o.timeoutMs = 30; o.resendMs = 5; o.timeouts = 3;
        auto p = MakeMemoryPair();
        Session h(std::move(p.first), o), c(std::move(p.second), o);
        CHECK(Connect(h, c, Settings(), ""));
        FrameInput pi;
        Session::Step s = Session::Step::Wait;
        const auto start = std::chrono::steady_clock::now();
        while (s != Session::Step::Failed && std::chrono::steady_clock::now() - start < std::chrono::seconds(3)) { s = h.Exchange(Make(0, 0), pi); Sleep1(); }
        CHECK(s == Session::Step::Failed && h.error() == "TIME OUT. DISCONNECTED.");
    }
    {  // the peer leaves (a clean exit, both machines end on the same frame, one first): the input it had already sent is still played, then the failure
        auto p = MakeMemoryPair();
        Session h(std::move(p.first)), c(std::move(p.second));
        CHECK(Connect(h, c, Settings(), ""));
        CHECK(Run(h, c, 10, 1000));
        const uint32_t d = h.inputDelay();
        c.Close();
        FrameInput pi;
        for (uint32_t i = 0; i < d; ++i) { CHECK(h.Exchange(Make(0, 10 + i), pi) == Session::Step::Ready); CHECK(pi == Make(1, 10 + i - d)); }
        CHECK(h.Exchange(Make(0, 10 + d), pi) == Session::Step::Failed && h.error() == "PLAYER DISCONNECTED.");
    }
    {  // desync detection: equal digests pass, a difference fails both sides (also when one side reports late)
        auto p = MakeMemoryPair();
        Session h(std::move(p.first)), c(std::move(p.second));
        CHECK(Connect(h, c, Settings(), ""));
        CHECK(Run(h, c, 10, 1000));
        h.ReportDigest(9, 0x1234567890ABCDEFull);
        c.Poll();
        CHECK(!h.failed() && !c.failed());
        c.ReportDigest(9, 0x1234567890ABCDEFull);
        h.Poll();
        CHECK(!h.failed() && !c.failed());
        c.ReportDigest(5, 1);
        h.Poll();
        h.ReportDigest(5, 2);  // peer's digest for frame 5 is already here
        CHECK(h.failed() && h.error() == "OUT OF SYNC." && h.desyncFrame() == 5);
        c.Poll();
        CHECK(c.failed() && c.error() == "OUT OF SYNC." && c.desyncFrame() == 5);
    }
    {  // wrong version or protocol on the reliable channel
        auto p = MakeMemoryPair();
        Session h(std::move(p.first));
        CHECK(h.Host(Settings()));
        p.second->Join("");
        CHECK(Until(h, h, 1000, [&] { return h.state() == Session::State::Handshake; }));
        p.second->SendReliable({1, 'T', 'O', 'D', 'N', 99, 0});  // hello with version 99
        CHECK(Until(h, h, 1000, [&] { return h.failed(); }));
        CHECK(h.error() == "DIFFERENT VERSION.");
    }
    for (const bool nat : {false, true}) {  // a NAT rewrites the peer's UDP source port: replies go to the port its datagrams come from
        // A hand-made client: it announces the UDP port `announced` over TCP and sends from `actual` (the same socket without a NAT, another one with).
        NativeOptions no; no.port = 0;
        NativeTransport ht(no);
        CHECK(ht.Host());
        Socket tcp, announced, actual;
        uint16_t pa = 0, pb = 0;
        CHECK(tcp.BeginConnect(0x7F000001, ht.LocalPort()) && announced.OpenUdp(0, &pa) && actual.OpenUdp(0, &pb) && pa != pb);
        Socket& from = nat ? actual : announced;
        const uint16_t fromPort = nat ? pb : pa;
        uint8_t hostPort[4] = {};
        size_t got = 0;
        bool sent = false, ready = false;
        for (int i = 0; i < 2000 && !ready; ++i) {
            const bool hostReady = ht.Poll() == Transport::Status::Ready;
            if (!sent && tcp.ConnectState() == Socket::Conn::Connected) {
                const uint8_t m[4] = {2, 0, uint8_t(pa), uint8_t(pa >> 8)};
                sent = tcp.Send(m, 4) == 4;
            }
            if (sent && got < 4) { const int r = tcp.Recv(hostPort + got, 4 - got); if (r > 0) got += size_t(r); }
            ready = hostReady && got == 4;
            Sleep1();
        }
        CHECK(ready);
        const uint16_t hostUdp = uint16_t(hostPort[2] | hostPort[3] << 8);
        const uint8_t hi[2] = {'h', 'i'};
        CHECK(from.SendTo(0x7F000001, hostUdp, hi, 2));
        uint8_t buf[16];
        int n = 0;
        for (int i = 0; i < 1000 && n <= 0; ++i) { n = ht.RecvDatagram(buf, sizeof buf); if (n <= 0) Sleep1(); }
        CHECK(n == 2 && buf[0] == 'h');
        const uint8_t yo[3] = {'y', 'o', '!'};
        CHECK(ht.SendDatagram(yo, 3));
        uint32_t ip = 0; uint16_t port = 0;
        int onFrom = 0;
        for (int i = 0; i < 1000 && onFrom <= 0; ++i) { onFrom = from.RecvFrom(buf, sizeof buf, &ip, &port); if (onFrom <= 0) Sleep1(); }
        CHECK(onFrom == 3 && buf[0] == 'y');                                      // the reply reaches the port the datagram came from
        if (nat) CHECK(announced.RecvFrom(buf, sizeof buf, &ip, &port) == 0);     // and not the announced one
    }
    {  // bad address, and nobody listening
        Session c(std::unique_ptr<Transport>(new NativeTransport()));
        CHECK(!c.Join("not an address"));
        CHECK(c.failed() && c.error() == "INVALID ADDRESS.");
        NativeOptions no; no.port = 0;
        auto ht = std::unique_ptr<NativeTransport>(new NativeTransport(no));
        CHECK(ht->Host());
        const uint16_t port = ht->LocalPort();
        ht->Close();
        Session c2(std::unique_ptr<Transport>(new NativeTransport()));
        CHECK(c2.Join("127.0.0.1:" + std::to_string(port)));
        CHECK(Until(c2, c2, 2000, [&] { return c2.failed(); }));
        CHECK(c2.error() == "CONNECTION FAILED.");
    }
    {  // a host keeps listening for as long as it takes (the connect time-out does not apply until someone connects)
        NativeOptions no; no.port = 0; no.connectTimeoutMs = 150;
        NativeTransport ht(no);
        CHECK(ht.Host());
        const uint16_t port = ht.LocalPort();
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (std::chrono::steady_clock::now() < until) { ht.Poll(); Sleep1(); }
        CHECK(ht.Poll() == Transport::Status::Pending);
        NativeOptions co; co.connectTimeoutMs = 150;
        NativeTransport ct(co);
        CHECK(ct.Join("127.0.0.1:" + std::to_string(port)));
        bool ready = false;
        for (int i = 0; i < 1000 && !ready; ++i) { ht.Poll(); ready = ct.Poll() == Transport::Status::Ready && ht.Poll() == Transport::Status::Ready; Sleep1(); }
        CHECK(ready);
    }
    std::printf(g_failed ? "net_test FAILED\n" : "net_test ok\n");
    return g_failed;
}
