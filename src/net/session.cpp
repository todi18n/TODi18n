#include <algorithm>
#include <cmath>
#include "net/session.h"
#include "net/protocol.h"

#include <chrono>
#include <random>

namespace net {
namespace {

constexpr uint32_t kMagic = 0x4E444F54;  // "TODN"
constexpr uint16_t kVersion = kProtocolVersion;
// reliable messages
enum : uint8_t { kHello = 1, kSettings = 2, kDigest = 3, kDesync = 4, kDict = 5, kDictAck = 6, kGo = 7, kPing = 8, kPong = 9 };
constexpr uint32_t kPings = 5;          // round trips measured for the input delay
constexpr size_t kDictChunk = 3900;     // the transport's messages are at most 4000 bytes
constexpr uint32_t kDictWindow = 4;     // chunks in flight
constexpr size_t kDigestsKept = 64;
// datagrams: token u32, type u8, frame u32, body
enum : uint8_t { kFrame = 0, kResent = 2, kRequest = 0xFF };
constexpr size_t kUdpHeader = 9;
constexpr size_t kMaxText = 255;
constexpr size_t kMaxPauseKeys = 16;
constexpr size_t kHistory = 16;      // frames of our packets kept for resend requests
constexpr uint32_t kAhead = 64;      // peer packets this far past the current frame are kept

void Put8(std::vector<uint8_t>& v, uint32_t x) { v.push_back(static_cast<uint8_t>(x)); }
void Put16(std::vector<uint8_t>& v, uint32_t x) { Put8(v, x); Put8(v, x >> 8); }
void Put32(std::vector<uint8_t>& v, uint32_t x) { Put16(v, x); Put16(v, x >> 16); }
uint32_t Get32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
uint16_t Get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

}  // namespace

std::vector<uint8_t> EncodeInput(const FrameInput& in) {
    std::vector<uint8_t> v;
    const size_t n = in.typingText.size() > kMaxText ? kMaxText : in.typingText.size();
    Put32(v, in.held);
    Put32(v, in.pressed);
    Put8(v, in.typingItems);
    Put8(v, in.typingMods);
    Put8(v, in.typingCancel ? 1 : 0);
    Put8(v, static_cast<uint32_t>(n));
    v.insert(v.end(), in.typingText.begin(), in.typingText.begin() + n);
    const size_t k = in.pauseKeys.size() > kMaxPauseKeys ? kMaxPauseKeys : in.pauseKeys.size();
    Put8(v, static_cast<uint32_t>(k));
    v.insert(v.end(), in.pauseKeys.begin(), in.pauseKeys.begin() + k);
    return v;
}

bool DecodeInput(const uint8_t* p, size_t n, FrameInput& out) {
    if (n < 13) return false;
    const size_t t = p[11];
    if (n < 13 + t || p[10] > 1) return false;
    const size_t k = p[12 + t];
    if (n != 13 + t + k || k > kMaxPauseKeys) return false;
    out.held = Get32(p);
    out.pressed = Get32(p + 4);
    out.typingItems = p[8];
    out.typingMods = p[9];
    out.typingCancel = p[10] != 0;
    out.typingText.assign(reinterpret_cast<const char*>(p + 12), t);
    out.pauseKeys.assign(reinterpret_cast<const char*>(p + 13 + t), k);
    return true;
}

Session::Session(std::unique_ptr<Transport> t, const Options& o) : t_(std::move(t)), opt_(o) {}

int64_t Session::Now() const {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void Session::Enter(State s) {
    state_ = s;
    stateSince_ = Now();
}

void Session::Fail(const char* why) {
    if (state_ == State::Failed) return;
    error_ = why;
    t_->Close();
    Enter(State::Failed);
}

void Session::Close() {
    t_->Close();  // the peer's next Poll fails with "PLAYER DISCONNECTED."
    inbox_.clear();
    history_.clear();
    if (state_ != State::Failed) state_ = State::Closed;
}

void Session::Reset() {
    t_->Close();
    inbox_.clear();
    history_.clear();
    myDigest_.clear();
    peerDigest_.clear();
    desyncFrame_ = 0;
    frame_ = 0;
    sent_ = false;
    timeoutCount_ = 0;
    error_.clear();
    helloSeen_ = settingsSeen_ = dictDone_ = false;
    waitedFrames_ = 0; worstWaitMs_ = 0; waiting_ = false; rttMs_ = -1; delay_ = 3;
    dictTotal_ = dictSent_ = dictAcked_ = 0;
    state_ = State::Idle;
}

bool Session::Host(const Settings& s) {
    Reset();
    host_ = true;
    settings_ = s;
    std::random_device rd;
    token_ = rd() ^ (rd() << 16);
    if (!t_->Host()) { Fail("CANNOT OPEN SESSION."); return false; }
    Enter(State::Connecting);
    return true;
}

bool Session::Join(const std::string& address) {
    Reset();
    host_ = false;
    if (!t_->Join(address)) { Fail("INVALID ADDRESS."); return false; }
    Enter(State::Connecting);
    return true;
}

void Session::PollConnecting() {
    switch (t_->Poll()) {
        case Transport::Status::Failed: Fail("CONNECTION FAILED."); return;
        case Transport::Status::Ready: break;
        default: return;
    }
    if (!host_) {
        std::vector<uint8_t> m;
        Put8(m, kHello);
        Put32(m, kMagic);
        Put16(m, kVersion);
        if (!t_->SendReliable(m)) { Fail("CONNECTION FAILED."); return; }
    }
    progress_ = Now();
    Enter(State::Handshake);
}

void Session::PollHandshake() {
    for (int guard = 0; guard < 64 && state_ == State::Handshake; ++guard) {
        std::vector<uint8_t> m;
        const int r = t_->RecvReliable(m);
        if (r < 0) { Fail("CONNECTION FAILED."); return; }
        if (r == 0) {
            // the host that has everything acknowledged waits for the player's go-ahead as long as it takes
            if (!(host_ && dictDone_) && Now() - progress_ > opt_.handshakeMs) Fail("CONNECTION FAILED.");
            return;
        }
        progress_ = Now();
        if (!HandshakeMessage(m)) return;
    }
}

uint32_t Session::DelayForRtt(int rttMs) {
    const double need = rttMs / 2.0 + 16.7 + 10.0;   // ms the packet may take: one-way trip, clock phase between the machines, jitter
    uint32_t d = static_cast<uint32_t>(std::ceil(need / 16.7));
    return d < kMinDelay ? kMinDelay : d > kMaxDelay ? kMaxDelay : d;
}

void Session::SendPing() {
    std::vector<uint8_t> m;
    Put8(m, kPing);
    Put8(m, ++pingSeq_);
    pingSent_ = Now();
    if (!t_->SendReliable(m)) Fail("CONNECTION FAILED.");
}

void Session::SendSettings() {
    if (settings_.dictionary.size() > kMaxDictionary) settings_.dictionary.clear();
    std::vector<uint8_t> s;
    Put8(s, kSettings);
    Put16(s, kVersion);
    Put32(s, token_);
    Put32(s, settings_.seedCounter);
    Put8(s, settings_.life);
    Put8(s, settings_.difficulty);
    Put8(s, settings_.cont);
    Put8(s, settings_.wordSize);
    const size_t n = settings_.language.size() > 15 ? 15 : settings_.language.size();
    Put8(s, static_cast<uint32_t>(n));
    s.insert(s.end(), settings_.language.begin(), settings_.language.begin() + n);
    Put32(s, static_cast<uint32_t>(settings_.dictionary.size()));
    Put8(s, delay_);
    if (!t_->SendReliable(s)) { Fail("CONNECTION FAILED."); return; }
    dictDone_ = settings_.dictionary.empty();
    SendDictionary();
}

void Session::SendDictionary() {
    const std::string& d = settings_.dictionary;
    while (dictSent_ < d.size() && dictSent_ - dictAcked_ < kDictWindow * kDictChunk) {
        const size_t n = std::min(kDictChunk, d.size() - dictSent_);
        std::vector<uint8_t> c;
        Put8(c, kDict);
        Put32(c, dictSent_);
        c.insert(c.end(), d.begin() + dictSent_, d.begin() + dictSent_ + n);
        if (!t_->SendReliable(c)) { Fail("CONNECTION FAILED."); return; }
        dictSent_ += static_cast<uint32_t>(n);
    }
}

void Session::StartPlaying() {
    Enter(State::Ready);
    waitSince_ = lastRequest_ = Now();
}

bool Session::Accept() {
    if (state_ != State::Review) return false;
    std::vector<uint8_t> m;
    Put8(m, kGo);
    if (!t_->SendReliable(m)) { Fail("CONNECTION FAILED."); return false; }
    StartPlaying();
    return true;
}

// false: the session failed or moved on
bool Session::HandshakeMessage(const std::vector<uint8_t>& m) {
    if (host_) {
        if (!helloSeen_) {
            if (m.size() != 7 || m[0] != kHello || Get32(&m[1]) != kMagic) { Fail("CONNECTION FAILED."); return false; }
            if (Get16(&m[5]) != kVersion) { Fail("DIFFERENT VERSION."); return false; }
            if (settings_.dictionary.size() > kMaxDictionary) settings_.dictionary.clear();
            helloSeen_ = true;
            pingsLeft_ = kPings;
            rtts_.clear();
            SendPing();
            return state_ == State::Handshake;
        }
        if (m.size() == 2 && m[0] == kPong && pingsLeft_ > 0 && m[1] == uint8_t(pingSeq_)) {   // a round trip measured
            rtts_.push_back(static_cast<int>(Now() - pingSent_));
            if (--pingsLeft_ > 0) { SendPing(); return state_ == State::Handshake; }
            std::vector<int> sorted = rtts_;
            std::sort(sorted.begin(), sorted.end());
            rttMs_ = sorted[sorted.size() - 2];   // the second worst: one stray spike does not count
            delay_ = opt_.delayFrames > 0 ? std::min<uint32_t>(std::max<uint32_t>(opt_.delayFrames, kMinDelay), kMaxDelay) : DelayForRtt(rttMs_);
            SendSettings();
            return state_ == State::Handshake;
        }
        if (m.size() == 5 && m[0] == kDictAck) {
            dictAcked_ = std::max(dictAcked_, Get32(&m[1]));
            dictDone_ = dictAcked_ >= settings_.dictionary.size();
            SendDictionary();
            return state_ == State::Handshake;
        }
        if (m.size() == 1 && m[0] == kGo && dictDone_) { StartPlaying(); return false; }
        Fail("CONNECTION FAILED.");
        return false;
    }
    if (m.size() == 2 && m[0] == kPing) {   // the host measures the round trip: answer at once
        std::vector<uint8_t> a;
        Put8(a, kPong);
        Put8(a, m[1]);
        if (!t_->SendReliable(a)) { Fail("CONNECTION FAILED."); return false; }
        return true;
    }
    if (!settingsSeen_) {
        if (m.size() < 21 || m[0] != kSettings) { Fail("CONNECTION FAILED."); return false; }
        if (Get16(&m[1]) != kVersion) { Fail("DIFFERENT VERSION."); return false; }
        if (m.size() != 21u + m[15]) { Fail("CONNECTION FAILED."); return false; }
        token_ = Get32(&m[3]);
        settings_.seedCounter = Get32(&m[7]);
        settings_.life = m[11];
        settings_.difficulty = m[12];
        settings_.cont = m[13];
        settings_.wordSize = m[14];
        settings_.language.assign(reinterpret_cast<const char*>(&m[16]), m[15]);
        dictTotal_ = Get32(&m[16 + m[15]]);
        delay_ = m[20 + m[15]];
        if (delay_ < kMinDelay || delay_ > kMaxDelay) { Fail("CONNECTION FAILED."); return false; }
        if (dictTotal_ > kMaxDictionary) { Fail("CONNECTION FAILED."); return false; }
        settings_.dictionary.clear();
        settingsSeen_ = true;
    } else if (m.size() > 5 && m[0] == kDict) {
        if (Get32(&m[1]) != settings_.dictionary.size() || settings_.dictionary.size() + (m.size() - 5) > dictTotal_) { Fail("CONNECTION FAILED."); return false; }
        settings_.dictionary.append(reinterpret_cast<const char*>(&m[5]), m.size() - 5);
        std::vector<uint8_t> a;
        Put8(a, kDictAck);
        Put32(a, static_cast<uint32_t>(settings_.dictionary.size()));
        if (!t_->SendReliable(a)) { Fail("CONNECTION FAILED."); return false; }
    } else { Fail("CONNECTION FAILED."); return false; }
    if (settingsSeen_ && settings_.dictionary.size() == dictTotal_) { Enter(State::Review); return false; }
    return true;
}

void Session::CompareDigest(uint32_t frame) {
    const auto a = myDigest_.find(frame), b = peerDigest_.find(frame);
    if (a == myDigest_.end() || b == peerDigest_.end()) return;
    const bool same = a->second == b->second;
    myDigest_.erase(a);
    peerDigest_.erase(b);
    if (same) return;
    desyncFrame_ = frame;
    std::vector<uint8_t> m;  // tell the peer why before closing (it has the same two digests and finds the same, but may close first)
    Put8(m, kDesync);
    Put32(m, frame);
    t_->SendReliable(m);
    Fail("OUT OF SYNC.");
}

void Session::ReportDigest(uint32_t frame, uint64_t digest) {
    if (state_ != State::Ready) return;
    myDigest_[frame] = digest;
    while (myDigest_.size() > kDigestsKept) myDigest_.erase(myDigest_.begin());
    std::vector<uint8_t> m;
    Put8(m, kDigest);
    Put32(m, frame);
    Put32(m, static_cast<uint32_t>(digest));
    Put32(m, static_cast<uint32_t>(digest >> 32));
    if (!t_->SendReliable(m)) { Fail("PLAYER DISCONNECTED."); return; }
    CompareDigest(frame);
}

void Session::PumpTcp() {
    // After the handshake the reliable channel carries the state digests and tells us the peer is gone.
    std::vector<uint8_t> m;
    for (int r; state_ == State::Ready && !peerGone_ && (r = t_->RecvReliable(m)) != 0;) {
        if (r < 0) { peerGone_ = true; return; }   // Exchange fails when the frames the peer sent before it left have been used up
        if (m.size() == 13 && m[0] == kDigest) {
            const uint32_t f = Get32(&m[1]);
            peerDigest_[f] = Get32(&m[5]) | uint64_t(Get32(&m[9])) << 32;
            while (peerDigest_.size() > kDigestsKept) peerDigest_.erase(peerDigest_.begin());
            CompareDigest(f);
        } else if (m.size() == 5 && m[0] == kDesync) {
            desyncFrame_ = Get32(&m[1]);
            Fail("OUT OF SYNC.");
        }
    }
}

void Session::SendPacket(uint8_t type, uint32_t frame, const std::vector<uint8_t>& body) {
    std::vector<uint8_t> p;
    Put32(p, token_);
    Put8(p, type);
    Put32(p, frame);
    p.insert(p.end(), body.begin(), body.end());
    t_->SendDatagram(p.data(), p.size());
}

void Session::SendFrame(uint32_t frame, bool resent) {
    for (const auto& h : history_)
        if (h.first == frame) { SendPacket(resent ? kResent : kFrame, frame, h.second); return; }
}

void Session::PumpUdp() {
    uint8_t buf[kUdpHeader + 12 + kMaxText + 16];
    for (int guard = 0; guard < 256; ++guard) {
        const int n = t_->RecvDatagram(buf, sizeof buf);
        if (n <= 0) break;
        if (static_cast<size_t>(n) < kUdpHeader || Get32(buf) != token_) continue;  // stray datagram
        const uint8_t type = buf[4];
        const uint32_t frame = Get32(buf + 5);
        if (type == kRequest) {
            if (static_cast<size_t>(n) == kUdpHeader) SendFrame(frame, true);
        } else if (type == kFrame || type == kResent) {
            if (frame + delay_ < frame_ || frame > frame_ + kAhead) continue;  // old duplicate or nonsense
            FrameInput in;
            if (DecodeInput(buf + kUdpHeader, static_cast<size_t>(n) - kUdpHeader, in)) inbox_.emplace(frame, std::move(in));
        }
    }
}

void Session::Poll() {
    switch (state_) {
        case State::Connecting: PollConnecting(); break;
        case State::Handshake: PollHandshake(); break;
        case State::Review: {   // waiting for the player: only a closed connection matters
            std::vector<uint8_t> m;
            if (t_->RecvReliable(m) < 0) Fail("PLAYER DISCONNECTED.");
            break;
        }
        case State::Ready:
            PumpTcp();
            if (state_ == State::Ready) PumpUdp();
            if (state_ == State::Ready && peerGone_ && inbox_.empty()) Fail("PLAYER DISCONNECTED.");   // nothing left of what the peer sent
            break;
        default: break;
    }
}

Session::Step Session::Exchange(const FrameInput& local, FrameInput& peer) {
    Poll();
    if (state_ == State::Failed) return Step::Failed;
    if (state_ != State::Ready) return Step::Wait;
    const int64_t now = Now();
    if (!sent_) {
        history_.emplace_back(frame_, EncodeInput(local));
        if (history_.size() > kHistory) history_.pop_front();
        SendFrame(frame_, false);
        sent_ = true;
        waitSince_ = lastRequest_ = now;
    }
    if (frame_ < delay_) {   // the first frames: the peer's input is the neutral one both machines start with
        peer = FrameInput{};
        ++frame_;
        sent_ = false;
        timeoutCount_ = 0;
        return Step::Ready;
    }
    const uint32_t need = frame_ - delay_;
    auto it = inbox_.find(need);
    if (it == inbox_.end()) {
        if (peerGone_) { Fail("PLAYER DISCONNECTED."); return Step::Failed; }
        if (now - waitSince_ > opt_.timeoutMs) {  // the original: 10 s, then a resend request, three times
            if (++timeoutCount_ >= opt_.timeouts) { Fail("TIME OUT. DISCONNECTED."); return Step::Failed; }
            waitSince_ = now;
        }
        if (now - lastRequest_ >= opt_.resendMs) {
            lastRequest_ = now;
            SendPacket(kRequest, need, {});  // lost packet? ask for it, and repeat ours in case the peer is waiting too
            SendFrame(frame_, true);
        }
        if (!waiting_) { waiting_ = true; ++waitedFrames_; }
        worstWaitMs_ = std::max<uint32_t>(worstWaitMs_, static_cast<uint32_t>(now - waitSince_));
        return Step::Wait;
    }
    waiting_ = false;
    peer = std::move(it->second);
    inbox_.erase(it);
    ++frame_;
    sent_ = false;
    timeoutCount_ = 0;
    return Step::Ready;
}

}  // namespace net
