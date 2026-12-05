#pragma once
// TOD build: scores are never queued for upload. Inert stand-in so play.cpp compiles unchanged.
#include <chrono>
#include <string>
#include "net/leaderboard.h"
namespace play {
class ScoreSubmissionQueue {
public:
    using Clock = std::chrono::steady_clock;
    bool Load(const std::string&) { return false; }
    bool Enqueue(const port::net::LeaderboardSubmission&) { return false; }
    void Tick(port::net::LeaderboardClient&, Clock::time_point = Clock::now()) {}
    uint64_t Revision() const { return 0; }
    const std::string& Status() const { return status_; }
private:
    std::string status_;
};
}  // namespace play
