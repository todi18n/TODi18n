// Transport over WebRTC data channels, for the browser (wasm) build. docs/NETWORK-WASM.md.
// Two channels to one peer: "rel" (ordered, reliable) and "dg" (unordered, maxRetransmits 0). The connection offer and answer are swapped
// by the page (webrtc_library.js: Module.todNet.offer/answer/accept), not by this class: Host() and Join() open the peer and return at
// once, Poll() is Pending until the page has completed the exchange and both channels are open.
#pragma once
#ifdef __EMSCRIPTEN__
#include "net/transport.h"

namespace net {

class WebRtcTransport : public Transport {
public:
    WebRtcTransport() = default;
    ~WebRtcTransport() override { Close(); }
    bool Host() override;
    bool Join(const std::string& address) override;   // the text is not used: the peer is completed by the page's signalling
    Status Poll() override;
    bool SendReliable(const std::vector<uint8_t>& msg) override;
    int RecvReliable(std::vector<uint8_t>& msg) override;
    bool SendDatagram(const uint8_t* data, size_t n) override;
    int RecvDatagram(uint8_t* buf, size_t cap) override;
    void Close() override;
    int PeerId() const { return id_; }   // the id the page's Module.todNet functions take

private:
    int id_ = -1;
    bool failed_ = false, closed_ = false;
};

}  // namespace net
#endif
