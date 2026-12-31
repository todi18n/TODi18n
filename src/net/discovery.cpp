#include "net/discovery.h"

#include <algorithm>
#include <chrono>


namespace net {
namespace {

constexpr uint8_t kProbe[4] = {'T', 'O', 'D', 'Q'}, kReply[4] = {'T', 'O', 'D', 'R'};

int64_t Now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

void AnswerProbes(Socket& s_, uint16_t sessionPort) {
    if (!s_.valid()) return;
    for (int guard = 0; guard < 16; ++guard) {   // a flood of probes must not stall the frame
        uint8_t buf[64];
        uint32_t ip = 0;
        uint16_t port = 0;
        const int n = s_.RecvFrom(buf, sizeof buf, &ip, &port);
        if (n <= 0) return;
        if (n != 6 || !std::equal(kProbe, kProbe + 4, buf)) continue;
        uint8_t r[8];
        std::copy(kReply, kReply + 4, r);
        r[4] = static_cast<uint8_t>(kProtocolVersion);
        r[5] = static_cast<uint8_t>(kProtocolVersion >> 8);
        r[6] = static_cast<uint8_t>(sessionPort);
        r[7] = static_cast<uint8_t>(sessionPort >> 8);
        s_.SendTo(ip, port, r, sizeof r);   // the reply is as small as the probe: no amplification
    }
}

std::string FoundHost::Address() const {
    std::string a = std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) + "." + std::to_string(ip & 255);
    if (port != kDefaultPort) a += ":" + std::to_string(port);
    return a;
}

bool Finder::Start(const Options& o) {
    Cancel();
    o_ = o;
    hosts_.clear();
    targets_ = BroadcastAddresses();
    targets_.push_back(0xFFFFFFFFu);   // the limited broadcast: the default route's interface, and the fallback when the interfaces cannot be listed
    if (o_.loopback) targets_.push_back(0x7F000001u);
    std::sort(targets_.begin(), targets_.end());
    targets_.erase(std::unique(targets_.begin(), targets_.end()), targets_.end());
    uint16_t bound = 0;
    if (!s_.OpenUdp(0, &bound) || !s_.SetBroadcast()) { s_.Close(); return false; }
    searching_ = true;
    start_ = Now();
    firstAnswer_ = 0;
    Probe();
    return true;
}

void Finder::Probe() {
    uint8_t p[6];
    std::copy(kProbe, kProbe + 4, p);
    p[4] = static_cast<uint8_t>(o_.version);
    p[5] = static_cast<uint8_t>(o_.version >> 8);
    for (uint32_t t : targets_) s_.SendTo(t, o_.port, p, sizeof p);
    lastProbe_ = Now();
}

bool Finder::Poll() {
    if (!searching_) return false;
    for (int guard = 0; guard < 64; ++guard) {
        uint8_t buf[64];
        uint32_t ip = 0;
        uint16_t port = 0;
        const int n = s_.RecvFrom(buf, sizeof buf, &ip, &port);
        if (n < 0) break;
        if (n == 0) break;
        if (n != 8 || !std::equal(kReply, kReply + 4, buf)) continue;
        const uint16_t version = static_cast<uint16_t>(buf[4] | buf[5] << 8), session = static_cast<uint16_t>(buf[6] | buf[7] << 8);
        if (version != o_.version || session == 0) continue;
        const auto same = [&](const FoundHost& h) { return h.ip == ip && h.port == session; };
        if (std::any_of(hosts_.begin(), hosts_.end(), same)) continue;   // the same host answers each probe, and via every target
        FoundHost h;
        h.ip = ip;
        h.port = session;
        hosts_.push_back(h);
        if (!firstAnswer_) firstAnswer_ = Now();
    }
    const int64_t now = Now();
    const bool done = firstAnswer_ ? now - firstAnswer_ >= o_.settleMs : now - start_ >= o_.windowMs;
    if (done) { Cancel(); return false; }
    if (!firstAnswer_ && now - lastProbe_ >= o_.repeatMs) Probe();
    return true;
}

}  // namespace net
