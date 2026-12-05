#pragma once
// Test control socket (POSIX only): a line protocol on a Unix-domain socket so scripts can read the game's state and
// drive it through the same input paths as the keyboard (HOTD2_CTL=/path/to/socket). One request line in, one reply
// line out. Not built on Windows; nothing listens unless HOTD2_CTL is set.
#ifndef _WIN32
#include <functional>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace port {

class CtlServer {
public:
    ~CtlServer() {
        for (Client& c : clients_) close(c.fd);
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
    bool Active() const { return fd_ >= 0; }
    // Accepts connections, reads the complete request lines and answers each through `handle`.
    void Poll(const std::function<std::string(const std::string&)>& handle) {
        if (fd_ < 0) return;
        for (;;) {
            const int c = accept(fd_, nullptr, nullptr);
            if (c < 0) break;
            fcntl(c, F_SETFL, fcntl(c, F_GETFL) | O_NONBLOCK);
            clients_.push_back({c, {}});
        }
        for (size_t i = 0; i < clients_.size();) {
            Client& c = clients_[i];
            char buf[4096];
            bool dead = false;
            for (;;) {
                const ssize_t n = read(c.fd, buf, sizeof(buf));
                if (n > 0) c.in.append(buf, size_t(n));
                else {
                    dead = n == 0;
                    break;
                }
            }
            size_t nl;
            while ((nl = c.in.find('\n')) != std::string::npos) {
                std::string line = c.in.substr(0, nl);
                c.in.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                std::string reply = handle(line) + "\n";
                for (size_t off = 0; off < reply.size();) {
                    const ssize_t w = send(c.fd, reply.data() + off, reply.size() - off, MSG_NOSIGNAL);
                    if (w <= 0) { dead = true; break; }
                    off += size_t(w);
                }
            }
            if (dead) {
                close(c.fd);
                clients_.erase(clients_.begin() + long(i));
            } else
                ++i;
        }
    }

private:
    struct Client {
        int fd;
        std::string in;
    };
    int fd_ = -1;
    std::string path_;
    std::vector<Client> clients_;
};

}  // namespace port
#endif
