// WebRtcTransport in a browser page (headless Chromium): two peers in one page, the offer and answer swapped by this test, then
// the Transport contract (reliable messages in order, datagrams, close) and a lock-step Session over it. Built only for wasm. No Asyncify: the test is a state machine that emscripten_set_main_loop_arg steps every millisecond or so; the page's JavaScript promises
// (the signalling) report back through Module.swapResult.
#include <emscripten.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "net/session.h"
#include "net/webrtc_transport.h"

using namespace net;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_failed = 1; } } while (0)

// Swaps the offer and answer between the two peers, as a page would with two players' pastes. Starts the swap; SwapResult() is 0 while it
// runs, the number of characters exchanged when it is done, -1 when it failed.
EM_JS(void, SwapStart, (int host, int client), {
  Module.swapResult = 0;
  (async () => {
    try {
      const offer = await Module.todNet.offer(host);
      const answer = await Module.todNet.answer(client, offer);
      await Module.todNet.accept(host, answer);
      Module.swapResult = offer.length + answer.length;
    } catch (e) { console.error('signalling', e); Module.swapResult = -1; }
  })();
});
EM_JS(int, SwapResult, (), { return Module.swapResult | 0; });

static FrameInput Make(int who, uint32_t f) {
    FrameInput in;
    in.held = f * 7 + who;
    in.pressed = (f & 1) ? 0x08u << (16 * who) : 0;
    in.typingMods = who ? 0x20 : 0x02;
    if (f % 3 == 0) in.typingText = std::string(1 + f % 4, char('a' + who + int(f % 20)));
    return in;
}


struct Test {
    enum Phase { Swap1, Ready1, Reliable, ReliableBack, Datagrams, SessionSwap, SessionUp, Frames, Closing, Done };
    Phase phase = Swap1;
    int tick = 0;   // ticks spent in the phase (the old loops' iteration limits)
    WebRtcTransport* h = new WebRtcTransport();
    WebRtcTransport* c = new WebRtcTransport();
    std::vector<uint8_t> big = std::vector<uint8_t>(4000);
    int got = 0;
    WebRtcTransport *th = nullptr, *tc = nullptr;
    std::unique_ptr<Session> host, client;
    uint32_t f = 0;
    bool dh = false, dc = false, ok = true;
    FrameInput ph, pc, lh, lc;

    Test() {
        for (size_t i = 0; i < big.size(); ++i) big[i] = uint8_t(i * 7);
        CHECK(h->Host() && c->Join(""));
        CHECK(h->Poll() == Transport::Status::Pending);
        SwapStart(h->PeerId(), c->PeerId());
    }
    void Go(Phase next) { phase = next; tick = 0; }
    // True: the phase ran out of ticks (the old loop's limit).
    bool Expired(int limit) { return ++tick > limit; }

    // One step; false when the test is over.
    bool Step() {
        std::vector<uint8_t> m;
        switch (phase) {
        case Swap1: {
            const int codeBytes = SwapResult();
            if (codeBytes == 0 && !Expired(5000)) break;
            CHECK(codeBytes > 0);
            std::printf("offer+answer codes: %d characters\n", codeBytes);
            Go(Ready1);
            break;
        }
        case Ready1:
            if (!(h->Poll() == Transport::Status::Ready && c->Poll() == Transport::Status::Ready) && !Expired(5000)) break;
            CHECK(h->Poll() == Transport::Status::Ready && c->Poll() == Transport::Status::Ready);
            // reliable: in order, both directions, whole messages up to 4000 bytes
            CHECK(h->SendReliable({1, 2, 3}));
            CHECK(h->SendReliable(big));
            CHECK(c->SendReliable({9}));
            got = 0;
            Go(Reliable);
            break;
        case Reliable:
            if (c->RecvReliable(m) == 1) { if (got == 0) CHECK((m == std::vector<uint8_t>{1, 2, 3})); else CHECK(m == big); ++got; }
            if (got < 2 && !Expired(3000)) break;
            CHECK(got == 2);
            Go(ReliableBack);
            break;
        case ReliableBack: {
            const int r = h->RecvReliable(m);
            if (r == 0 && !Expired(3000)) break;
            CHECK((m == std::vector<uint8_t>{9}));
            CHECK(!h->SendReliable(std::vector<uint8_t>(4001)));
            // datagrams: a burst both ways arrives (a loopback loses nothing), sizes kept
            uint8_t d[512];
            for (int i = 0; i < 20; ++i) { std::memset(d, i, sizeof(d)); CHECK(h->SendDatagram(d, 100 + i)); }
            got = 0;
            Go(Datagrams);
            break;
        }
        case Datagrams: {
            uint8_t b[512], d[512] = {0};
            const int n = c->RecvDatagram(b, sizeof(b));
            if (n > 0) { CHECK(n >= 100 && n < 120 && b[0] == n - 100); ++got; }   // unordered: the size says which one
            if (got < 20 && !Expired(3000)) break;
            CHECK(got >= 15);   // not reliable by contract, but nothing is lost on a loopback in practice
            CHECK(!c->SendDatagram(d, 513));
            // a lock-step session over fresh peers (the Session opens its own transports)
            th = new WebRtcTransport();
            tc = new WebRtcTransport();
            host.reset(new Session{std::unique_ptr<Transport>(th)});
            client.reset(new Session{std::unique_ptr<Transport>(tc)});
            Settings s;
            s.difficulty = 1;
            CHECK(host->Host(s) && client->Join(""));
            SwapStart(th->PeerId(), tc->PeerId());
            Go(SessionSwap);
            break;
        }
        case SessionSwap: {
            const int r = SwapResult();
            if (r == 0 && !Expired(5000)) break;
            CHECK(r > 0);
            std::printf("  peers %d %d status %d %d\n", th->PeerId(), tc->PeerId(), int(th->Poll()), int(tc->Poll()));
            Go(SessionUp);
            break;
        }
        case SessionUp: {
            host->Poll(); client->Poll();
            if (host->reviewing()) host->Accept();
            if (client->reviewing()) client->Accept();
            if (host->failed() || client->failed()) {
                std::printf("  session failed after %d polls: host '%s' client '%s'\n", tick, host->error().c_str(), client->error().c_str());
                ok = false; CHECK(ok); Go(Closing);
                break;
            }
            if (!(host->ready() && client->ready())) {
                if (Expired(8000)) { ok = false; CHECK(ok); Go(Closing); }
                break;
            }
            f = 0; dh = dc = false; lh = Make(0, 0); lc = Make(1, 0);
            Go(Frames);
            break;
        }
        case Frames: {
            host->Poll(); client->Poll();
            if (!dh) { auto st = host->Exchange(lh, ph); if (st == Session::Step::Ready) dh = true; else if (st == Session::Step::Failed) { ok = false; } }
            if (!dc) { auto st = client->Exchange(lc, pc); if (st == Session::Step::Ready) dc = true; else if (st == Session::Step::Failed) { ok = false; } }
            if (!ok) { CHECK(ok); Go(Closing); break; }
            if (!(dh && dc)) {
                if (Expired(3000)) { std::printf("  stuck at frame %u\n", f); ok = false; CHECK(ok); Go(Closing); }
                break;
            }
            const uint32_t d = host->inputDelay();
            if (!(ph == (f >= d ? Make(1, f - d) : FrameInput{})) || !(pc == (f >= d ? Make(0, f - d) : FrameInput{}))) { std::printf("  wrong input at frame %u\n", f); ok = false; }
            if (!ok || ++f >= 300) { CHECK(ok); Go(Closing); break; }
            dh = dc = false; lh = Make(0, f); lc = Make(1, f); tick = 0;
            break;
        }
        case Closing:
            if (tick == 0) h->Close();   // the other side's reliable channel reports it
            {
                const int r = c->RecvReliable(m);
                if (r == 0 && !Expired(5000)) break;
                CHECK(r == -1);
                CHECK(c->Poll() == Transport::Status::Ready || c->Poll() == Transport::Status::Failed);
            }
            Go(Done);
            break;
        case Done:
            return false;
        }
        return true;
    }
};

int main() {
    // Every step is a timer tick of about a millisecond (the browser may stretch it): the polls of the old loops slept 1 ms too.
    emscripten_set_main_loop_arg([](void* arg) {
        auto* t = static_cast<Test*>(arg);
        if (!t->Step()) {
            std::printf(g_failed ? "webrtc_transport_test: FAILED\n" : "webrtc_transport_test: ok\n");
            emscripten_cancel_main_loop();
        }
    }, new Test(), 1000, 1);
    return g_failed;
}
