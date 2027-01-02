#ifdef __EMSCRIPTEN__
#include "net/webrtc_transport.h"

extern "C" {
int todnet_open(int role);
int todnet_state(int id);
int todnet_send_rel(int id, const uint8_t* p, int n);
int todnet_send_dg(int id, const uint8_t* p, int n);
int todnet_peek_rel(int id);
int todnet_take_rel(int id, uint8_t* p);
int todnet_peek_dg(int id);
int todnet_take_dg(int id, uint8_t* p, int cap);
void todnet_close(int id);
}

namespace net {

bool WebRtcTransport::Host() {
    if (id_ >= 0 && !closed_) return false;
    failed_ = closed_ = false;
    id_ = todnet_open(0);
    return id_ >= 0;
}

bool WebRtcTransport::Join(const std::string&) {
    if (id_ >= 0 && !closed_) return false;
    failed_ = closed_ = false;
    id_ = todnet_open(1);
    return id_ >= 0;
}

Transport::Status WebRtcTransport::Poll() {
    if (id_ < 0) return Status::Idle;
    if (closed_) return Status::Failed;
    if (failed_) return Status::Failed;
    switch (todnet_state(id_)) {
    case 1: return Status::Ready;
    case 2: failed_ = true; return Status::Failed;
    default: return Status::Pending;
    }
}

bool WebRtcTransport::SendReliable(const std::vector<uint8_t>& msg) {
    return id_ >= 0 && !msg.empty() && msg.size() <= 4000 && todnet_send_rel(id_, msg.data(), int(msg.size())) != 0;
}

int WebRtcTransport::RecvReliable(std::vector<uint8_t>& msg) {
    if (id_ < 0) return -1;
    const int n = todnet_peek_rel(id_);
    if (n <= 0) return n;
    msg.resize(size_t(n));
    todnet_take_rel(id_, msg.data());
    return 1;
}

bool WebRtcTransport::SendDatagram(const uint8_t* data, size_t n) {
    return id_ >= 0 && n > 0 && n <= 512 && todnet_send_dg(id_, data, int(n)) != 0;
}

int WebRtcTransport::RecvDatagram(uint8_t* buf, size_t cap) {
    if (id_ < 0) return -1;
    const int n = todnet_peek_dg(id_);
    if (n <= 0) return n;
    return todnet_take_dg(id_, buf, int(cap));
}

void WebRtcTransport::Close() {
    if (id_ >= 0 && !closed_) todnet_close(id_);
    closed_ = true;   // a later Host() / Join() opens a new peer; until then the receives report the close
}

}  // namespace net
#endif
