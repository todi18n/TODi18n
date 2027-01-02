#pragma once
// Key light stream: the tutorial laptop's glowing keys on a Unix-domain socket (TOD_LEDS=/path/to/socket; on Windows TOD_LEDS=PORT or
// 127.0.0.1:PORT, a TCP socket that only listens on the loopback interface), so a script can
// light the same keys on a real keyboard (tools/keychron_leds.py). The game listens, any number of clients connect, and every client gets one
// text line whenever the state changes: "K <index>:<level> <index>:<level> ...\n" while the tutorial keyboard runs (indices of the game's key
// table, see World::TutorialLitKeys; level in percent; a bare "K\n" when no key glows), "-\n" when it does not run. A new client first
// receives the current state. Nothing listens unless TOD_LEDS is set.
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "keychron_hid.h"

namespace port {

// The stream can also go straight to a Keychron C3 Pro 8K plugged into this machine (OpenKeyboard, keychron_hid.h).
class LedSink {
public:
    ~LedSink() {
        for (SOCKET c : clients_) closesocket(c);
        if (fd_ != INVALID_SOCKET) closesocket(fd_);
        if (started_) WSACleanup();
    }
    // spec: "PORT" or "127.0.0.1:PORT" (loopback only: the stream must not leave the machine).
    bool Open(const std::string& spec) {
        const size_t colon = spec.rfind(':');
        const std::string host = colon == std::string::npos ? "127.0.0.1" : spec.substr(0, colon);
        const int port = atoi(colon == std::string::npos ? spec.c_str() : spec.c_str() + colon + 1);
        if (port <= 0 || port > 65535) return false;
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        started_ = true;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(u_short(port));
        if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1 || (ntohl(a.sin_addr.s_addr) >> 24) != 127) return false;
        fd_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd_ == INVALID_SOCKET) return false;
        u_long nb = 1;
        if (bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(fd_, 4) != 0 || ioctlsocket(fd_, FIONBIO, &nb) != 0) {
            closesocket(fd_);
            fd_ = INVALID_SOCKET;
            return false;
        }
        return true;
    }
    // The keyboard itself, no TOD_LEDS and no helper process; false when there is no such keyboard.
    bool OpenKeyboard() {
        auto kb = std::make_unique<KeychronHid>();
        if (!kb->Open()) return false;
        kb_ = std::move(kb);
        return true;
    }
    bool Active() const { return fd_ != INVALID_SOCKET || kb_; }
    bool HasClients() const { return !clients_.empty() || kb_; }
    void Update(bool active, const std::vector<std::pair<int, float>>& lit) {
        std::string line = active ? "K" : "-";
        if (active) for (const auto& [index, level] : lit) line += " " + std::to_string(index) + ":" + std::to_string(int(level * 100.f + .5f));
        line += "\n";
        if (kb_ && line != kbLast_) {
            kbLast_ = line;
            kb_->Set(line);
        }
        if (fd_ == INVALID_SOCKET) return;
        std::vector<SOCKET> fresh;
        for (;;) {
            const SOCKET c = accept(fd_, nullptr, nullptr);
            if (c == INVALID_SOCKET) break;
            u_long nb = 1;
            ioctlsocket(c, FIONBIO, &nb);
            clients_.push_back(c);
            fresh.push_back(c);
        }
        if (clients_.empty()) return;
        for (SOCKET c : fresh) Send(c, line);
        if (line == last_ && fresh.empty()) return;
        last_ = line;
        for (size_t i = 0; i < clients_.size();) {
            if (std::find(fresh.begin(), fresh.end(), clients_[i]) != fresh.end() || Send(clients_[i], line)) ++i;
            else {
                closesocket(clients_[i]);
                clients_.erase(clients_.begin() + long(i));
            }
        }
    }

private:
    static bool Send(SOCKET fd, const std::string& s) { return send(fd, s.data(), int(s.size()), 0) == int(s.size()); }
    SOCKET fd_ = INVALID_SOCKET;
    bool started_ = false;
    std::string last_ = "-\n";
    std::vector<SOCKET> clients_;
    std::unique_ptr<KeychronHid> kb_;
    std::string kbLast_;
};

}  // namespace port
#else
#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "keychron_hid.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// The browser: the page (src/wasm/keychron.js) talks WebHID to a Keychron the user connected with its button; the lines of the stream go there.
EM_JS(int, TodKeysConnected, (), { return Module.todKeys && Module.todKeys.connected ? 1 : 0; });
EM_JS(void, TodKeysSet, (const char* line), { if (Module.todKeys) Module.todKeys.set(UTF8ToString(line)); });
#endif

namespace port {

class LedSink {
public:
    ~LedSink() {
        for (int c : clients_) close(c);
        if (fd_ >= 0) {
            close(fd_);
            unlink(path_.c_str());
        }
    }
    bool Open(const std::string& path) {
        sockaddr_un a{};
        if (path.size() >= sizeof(a.sun_path)) return false;
        path_ = path;
        unlink(path.c_str());
        fd_ = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd_ < 0) return false;
        a.sun_family = AF_UNIX;
        std::copy(path.begin(), path.end(), a.sun_path);
        if (bind(fd_, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(fd_, 4) != 0) {
            close(fd_);
            fd_ = -1;
            return false;
        }
        fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) | O_NONBLOCK);
        return true;
    }
    // The keyboard itself, no TOD_LEDS and no helper process; false when there is no such keyboard or no permission for it (udev rule).
    bool OpenKeyboard() {
        auto kb = std::make_unique<KeychronHid>();
        if (!kb->Open()) return false;
        kb_ = std::move(kb);
        return true;
    }
    bool Active() const { return fd_ >= 0 || kb_ || BrowserKeyboard(); }
    bool HasClients() const { return !clients_.empty() || kb_ || BrowserKeyboard(); }  // (a client that connected since the last Update is not counted yet)
    // Call once per frame with the glowing keys (index, level): accepts new clients and sends the line when the set changed.
    void Update(bool active, const std::vector<std::pair<int, float>>& lit) {
        if (kb_ || BrowserKeyboard()) {
            std::string line = active ? "K" : "-";
            if (active) for (const auto& [index, level] : lit) line += " " + std::to_string(index) + ":" + std::to_string(int(level * 100.f + .5f));
            line += "\n";
            if (line != kbLast_) {
                kbLast_ = line;
                if (kb_) kb_->Set(line);
#ifdef __EMSCRIPTEN__
                else TodKeysSet(line.c_str());
#endif
            }
        }
        if (fd_ < 0) return;
        std::vector<int> fresh;
        for (;;) {
            const int c = accept(fd_, nullptr, nullptr);
            if (c < 0) break;
            fcntl(c, F_SETFL, fcntl(c, F_GETFL) | O_NONBLOCK);
            clients_.push_back(c);
            fresh.push_back(c);
        }
        if (clients_.empty()) return;  // nobody listens: no work at all
        std::string line = active ? "K" : "-";
        if (active) for (const auto& [index, level] : lit) line += " " + std::to_string(index) + ":" + std::to_string(int(level * 100.f + .5f));
        line += "\n";
        for (int c : fresh) Send(c, line);  // a new client first gets the current state
        if (line == last_ && fresh.empty()) return;
        last_ = line;
        for (size_t i = 0; i < clients_.size();) {
            if (std::find(fresh.begin(), fresh.end(), clients_[i]) != fresh.end() || Send(clients_[i], line)) ++i;
            else {
                close(clients_[i]);
                clients_.erase(clients_.begin() + long(i));
            }
        }
    }

private:
    static bool BrowserKeyboard() {
#ifdef __EMSCRIPTEN__
        return TodKeysConnected() != 0;
#else
        return false;
#endif
    }
    static bool Send(int fd, const std::string& s) { return send(fd, s.data(), s.size(), MSG_NOSIGNAL | MSG_DONTWAIT) == ssize_t(s.size()); }
    int fd_ = -1;
    std::string path_, last_ = "-\n", kbLast_;
    std::vector<int> clients_;
    std::unique_ptr<KeychronHid> kb_;
};

}  // namespace port
#endif
