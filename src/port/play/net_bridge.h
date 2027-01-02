// The host program's side of network play: owns the net::Session, answers the world's Network screen (game::WorldNetwork) and runs the
// lock-step exchange around World::Step. Design and status: docs/NETWORK.md.
#pragma once
#include <deque>
#include <memory>
#include <string>

#include "game/world.h"
#include "net/discovery.h"
#include "net/native_transport.h"
#include "net/session.h"
#ifdef __EMSCRIPTEN__
#include "net/webrtc_transport.h"
#endif

namespace play {

class NetBridge : public game::WorldNetwork {
public:
    static constexpr uint32_t kDigestEvery = 300;   // frames between state digests (about 5 s)

    explicit NetBridge(uint16_t port = net::kDefaultPort);
    ~NetBridge() override { End(); }

    // game::WorldNetwork (the Network screen)
    bool Host(const game::WorldNetSettings& mine) override;
    bool Join(const std::string& address) override;
    bool Search() override;
    bool NeedsAddress() const override {
#ifdef __EMSCRIPTEN__
        return false;   // the page swaps connection codes; there is no address to type
#else
        return true;
#endif
    }
    bool SearchPoll(std::vector<std::string>& hosts) override;
    void SearchCancel() override { finder_.Cancel(); }
    State Poll() override;
    void Cancel() override;
    bool Accept() override;

    // After Poll() reported Ready: the rules in force (the host's), the dictionary language to load, and this machine's player slot.
    game::WorldNetSettings Rules() const;
    const std::string& Language() const { return language_; }
    int Slot() const { return session_ ? session_->localSlot() : 0; }
    // The game has started: from now on every frame goes through Exchange().
    void Begin();
    bool Playing() const { return playing_; }
    uint32_t InputDelay() const { return session_ ? session_->inputDelay() : 0; }

    enum class Frame { Wait, Ready, Ended };
    // One lock-step frame. `local` is this machine's input as just gathered; while the peer's input has not arrived the call returns Wait (call
    // again next iteration with the newly gathered input, nothing is lost: it joins the next frame). Ready: out[0] / out[1] are the two
    // players' inputs for the frame (host = slot 0). Ended: the session failed, see Error().
    Frame Exchange(const game::WorldInput& local, game::WorldInput out[2]);
    // After World::Step of an exchanged frame: report the state digest on every kDigestEvery-th frame.
    void AfterStep(const game::World& world);
    const std::string& Error() const { return error_; }
    uint32_t DesyncFrame() const { return session_ ? session_->desyncFrame() : 0; }
    void End();   // leave the session (also on the way back to the title)

private:
    std::unique_ptr<net::Session> session_;
    net::Finder finder_;
    uint16_t port_;
    std::string language_, previousLanguage_;   // previousLanguage_: the guest's own language, back at End() when the host's was loaded
    bool languageSwitched_ = false;
    net::Settings rules_;
    bool playing_ = false, sent_ = false, reviewed_ = false, replaces_ = false, installed_ = false;
    game::WorldInput cur_, carry_;
    std::deque<game::WorldInput> mine_;   // our inputs not applied yet (the input delay)
    std::string error_;
};

}  // namespace play
