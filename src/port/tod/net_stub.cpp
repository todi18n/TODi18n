// Typing of the Dead build (target `tod`): the port's online code is NOT linked. This file gives the few symbols
// play.cpp still names the same API as net/netplay.h and net/leaderboard.h, all inert: no socket is ever opened,
// nothing resolves a name, nothing is sent. (docs/TOD-PARITY-PLAN.md section 6)
#include "net/leaderboard.h"
#include "net/netplay.h"

namespace port::net {

std::string EncodeCode(const uint8_t[4], uint16_t) { return {}; }
bool DecodeCode(const std::string&, uint8_t[4], uint16_t*) { return false; }

Session::Session() {}
Session::~Session() {}
bool Session::Host(uint16_t, std::string* e) { if (e) *e = "online play is not part of this build"; return false; }
bool Session::Join(const std::string&, uint16_t, std::string* e) { return Host(0, e); }
bool Session::OpenJoiner(uint16_t, std::string* e) { return Host(0, e); }
bool Session::QueryPublicEndpoint(std::string* e) { return Host(0, e); }
bool Session::SetPeerCode(const std::string&, std::string* e) { return Host(0, e); }
bool Session::SetLobbyServer(const std::string&, uint16_t, std::string* e) { return Host(0, e); }
void Session::LobbyCreate(uint8_t, int, bool) {}
void Session::LobbyRefresh() {}
void Session::LobbyLeave() {}
void Session::PollLobbyCleanup() {}
bool Session::LobbyCancellationPending() const { return false; }
bool Session::IsCancelledLobbyRoom(uint32_t) const { return false; }
void Session::LobbyList() {}
void Session::LobbyJoin(uint32_t, uint32_t) {}
double Session::LobbySilence() const { return 0.0; }
void Session::Poll() {}
double Session::SecondsSinceRemote() const { return 0.0; }
void Session::BeginHistory(uint32_t) {}
bool Session::SaveTicket(const std::string&) const { return false; }
bool Session::LoadTicket(const std::string&, std::string* e) { return Host(0, e); }
bool Session::HasTicket(const std::string&) const { return false; }
void Session::Abandon(bool) {}
void Session::ContinueAlone(uint32_t) {}
bool Session::PlayingAlone() const { return false; }
bool Session::CatchingUp() const { return false; }
void Session::ReplayStarted(uint32_t) {}
bool Session::ReplayFrame(uint32_t, FrameInput[2], uint32_t*) const { return false; }
void Session::RecordFrame(uint32_t, const FrameInput[2], uint32_t) {}
bool Session::FinishRecovery(uint32_t) { return false; }
void Session::PushLocal(uint32_t, const FrameInput&) {}
bool Session::LocalInput(uint32_t, FrameInput*) const { return false; }
bool Session::RemoteInput(uint32_t, FrameInput*) const { return false; }
void Session::Send() {}
void Session::ReportHash(uint32_t, uint32_t) {}
bool Session::Desynced(uint32_t*, uint32_t*, uint32_t*) const { return false; }
Session::Stats Session::GetStats() const { return {}; }
void Session::Close() {}
void Session::Reset() {}

bool ValidLeaderboardSubmission(const LeaderboardSubmission&) { return false; }
std::array<uint8_t, 16> NewLeaderboardRunId() { return {}; }

struct LeaderboardClient::Impl { std::vector<LeaderboardEntry> entries; std::string error; };
LeaderboardClient::LeaderboardClient() : impl_(new Impl) {}
LeaderboardClient::~LeaderboardClient() {}
bool LeaderboardClient::Configure(const std::string&, uint16_t, uint32_t, std::string* e) { if (e) *e = "online rankings are not part of this build"; return false; }
void LeaderboardClient::Query(int) {}
bool LeaderboardClient::Submit(const LeaderboardSubmission&, std::string* e) { if (e) *e = "online rankings are not part of this build"; return false; }
void LeaderboardClient::Poll() {}
bool LeaderboardClient::Busy() const { return false; }
bool LeaderboardClient::Ready() const { return false; }
bool LeaderboardClient::SubmissionFinished() const { return false; }
bool LeaderboardClient::LastSubmitAccepted() const { return false; }
bool LeaderboardClient::LastSubmitRetryable() const { return false; }
uint8_t LeaderboardClient::LastSubmitStatus() const { return 255; }
uint64_t LeaderboardClient::Revision() const { return 0; }
int LeaderboardClient::Table() const { return 0; }
const std::vector<LeaderboardEntry>& LeaderboardClient::Entries() const { return impl_->entries; }
const std::string& LeaderboardClient::Error() const { return impl_->error; }

}  // namespace port::net
