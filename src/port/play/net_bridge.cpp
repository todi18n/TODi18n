#include "port/play/net_bridge.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/world_digest.h"

namespace play {
namespace {

net::FrameInput ToFrame(const game::WorldInput& in) {
    net::FrameInput f;
    f.held = in.held;
    f.pressed = in.pressed;
    f.typingText = in.typingText.substr(0, 255);
    f.typingCancel = in.typingCancel;
    f.typingItems = in.typingItems;
    f.typingMods = in.typingMods;
    f.pauseKeys = in.pauseKeys.substr(0, 16);
    return f;
}

game::WorldInput FromFrame(const net::FrameInput& f) {
    game::WorldInput in;
    in.held = f.held;
    in.pressed = f.pressed;
    in.typingText = f.typingText;
    in.typingCancel = f.typingCancel;
    in.typingItems = f.typingItems;
    in.typingMods = f.typingMods;
    in.pauseKeys = f.pauseKeys;
    return in;
}

// Input gathered while the previous frame was still waiting for the peer: edges and typed characters add up, held state is the latest.
void Merge(game::WorldInput& into, const game::WorldInput& more) {
    into.held = more.held;
    into.pressed |= more.pressed;
    into.typingText += more.typingText;
    if (into.typingText.size() > 255) into.typingText.resize(255);
    into.typingCancel = into.typingCancel || more.typingCancel;
    into.typingItems |= more.typingItems;
    into.typingMods = more.typingMods;
    into.pauseKeys += more.pauseKeys;
    if (into.pauseKeys.size() > 16) into.pauseKeys.resize(16);
}

// The browser has WebRTC data channels only (the page swaps the connection codes); everything else uses sockets.
std::unique_ptr<net::Transport> MakeTransport(const net::NativeOptions* no) {
#ifdef __EMSCRIPTEN__
    (void)no;
    return std::unique_ptr<net::Transport>(new net::WebRtcTransport());
#else
    return std::unique_ptr<net::Transport>(no ? new net::NativeTransport(*no) : new net::NativeTransport());
#endif
}

}  // namespace

NetBridge::NetBridge(uint16_t port) : port_(port) {}

bool NetBridge::Host(const game::WorldNetSettings& mine) {
    End();
    net::NativeOptions no;
    no.port = port_;
    net::Options options;
    session_.reset(new net::Session(MakeTransport(&no), options));
    net::Settings s;
    s.difficulty = static_cast<uint8_t>(mine.difficulty);
    s.life = static_cast<uint8_t>(mine.lives);
    s.cont = static_cast<uint8_t>(mine.continues);
    s.wordSize = static_cast<uint8_t>(mine.wordSize);
    s.language = std::string(game::TypingLanguageCode());
    s.dictionary = game::DictionaryUserJson();   // the guest plays with these edits
    return session_->Host(s);
}

bool NetBridge::Join(const std::string& address) {
    End();
    session_.reset(new net::Session(MakeTransport(nullptr)));
    return session_->Join(address);
}

bool NetBridge::Search() {
#ifdef __EMSCRIPTEN__
    return false;   // no broadcast in a browser
#endif
    End();
    return finder_.Start();
}

bool NetBridge::SearchPoll(std::vector<std::string>& hosts) {
    if (finder_.Poll()) return false;
    hosts.clear();
    for (const net::FoundHost& h : finder_.hosts()) hosts.push_back(h.Address());
    return true;
}

game::WorldNetwork::State NetBridge::Poll() {
    if (!session_) return State::Idle;
    session_->Poll();
    if (session_->failed()) { error_ = session_->error(); return State::Failed; }
    if (session_->reviewing()) {   // guest: the host's rules and word lists have arrived
        if (!reviewed_) {
            rules_ = session_->settings();
            language_ = rules_.language;
            // This machine must be able to play the host's dictionary: without it the two simulations differ at the first word.
            if (game::TypingLanguageCode() != language_) {
                const std::string own(game::TypingLanguageCode());
                if (!game::TypingLanguageSet(language_)) {
                    error_ = "DIFFERENT LANGUAGE.";
                    End();
                    return State::Failed;
                }
                if (!languageSwitched_) { previousLanguage_ = own; languageSwitched_ = true; }   // the player's own language comes back in End()
            }
            reviewed_ = true;
            const std::string own = game::DictionaryUserJson();   // loaded with the language: the player's own edits
            replaces_ = !own.empty() && own != rules_.dictionary;
        }
        if (replaces_) return State::Review;   // the screen asks the player first
        return Accept() ? State::Ready : State::Failed;
    }
    if (!session_->ready()) return State::Connecting;
    if (session_->isHost()) { rules_ = session_->settings(); language_ = rules_.language; }
    return State::Ready;
}

bool NetBridge::Accept() {
    if (!session_ || !session_->reviewing()) return false;
    std::string problem;
    if (!game::DictionaryNetworkInstall(session_->settings().dictionary, problem)) {   // nothing of the player's own is touched
        error_ = "DIFFERENT DICTIONARY.";
        std::fprintf(stderr, "network: the host's word lists cannot be used: %s\n", problem.c_str());
        End();
        return false;
    }
    installed_ = true;
    std::fprintf(stderr, "network: playing with the host's word lists (%zu bytes of edits%s)\n", session_->settings().dictionary.size(), replaces_ ? ", replacing the player's own" : "");
    return session_->Accept();
}

void NetBridge::Cancel() { End(); }

game::WorldNetSettings NetBridge::Rules() const {
    game::WorldNetSettings r;
    r.difficulty = rules_.difficulty;
    r.lives = rules_.life;
    r.continues = rules_.cont;
    r.wordSize = rules_.wordSize;
    return r;
}

void NetBridge::Begin() {
    playing_ = true;
    sent_ = false;
    cur_ = carry_ = game::WorldInput{};
    mine_.assign(session_ ? session_->inputDelay() : 3, game::WorldInput{});   // our own input is applied as late as the peer's (Session::inputDelay)
}

NetBridge::Frame NetBridge::Exchange(const game::WorldInput& local, game::WorldInput out[2]) {
    if (!session_ || !playing_) return Frame::Ended;
    if (!sent_) {
        cur_ = carry_;
        Merge(cur_, local);
        carry_ = game::WorldInput{};
        sent_ = true;
    } else {
        Merge(carry_, local);
    }
    net::FrameInput peer;
    switch (session_->Exchange(ToFrame(cur_), peer)) {
    case net::Session::Step::Wait: return Frame::Wait;
    case net::Session::Step::Failed: error_ = session_->error(); End(); return Frame::Ended;
    case net::Session::Step::Ready: break;
    }
    sent_ = false;
    const int me = session_->localSlot();
    mine_.push_back(cur_);
    out[me] = mine_.front();
    mine_.pop_front();
    out[1 - me] = FromFrame(peer);
    return Frame::Ready;
}

void NetBridge::AfterStep(const game::World& world) {
    if (!session_ || !playing_) return;
    const uint32_t done = session_->frame();   // frames exchanged and stepped so far
    if (done % kDigestEvery != 0) return;
    uint64_t digest = game::WorldDigest(world);
    session_->ReportDigest(done - 1, digest);
}

void NetBridge::End() {
    if (session_ && playing_)
        std::fprintf(stderr, "network: input delay %u frames%s, %llu of %u frames had to wait for the peer (worst %u ms)\n", session_->inputDelay(),
                     session_->rttMs() >= 0 ? (" (round trip " + std::to_string(session_->rttMs()) + " ms)").c_str() : "",
                     static_cast<unsigned long long>(session_->waitedFrames()), session_->frame(), session_->worstWaitMs());
    if (session_) session_->Close();
    if (installed_) { game::DictionaryNetworkEnd(); installed_ = false; }   // the player's own word lists are back
    if (languageSwitched_) {
        game::TypingLanguageSet(previousLanguage_);
        std::fprintf(stderr, "network: the player's own language '%s' is back\n", previousLanguage_.c_str());
        languageSwitched_ = false;
    }   // and the player's own language
    reviewed_ = replaces_ = false;
    playing_ = false;
    sent_ = false;
}

}  // namespace play
