// Typing of the Dead build: no update check, no installer, no data download (see net_stub.cpp).
#include "update/naomi_audio_content.h"
#include "update/naomi_content.h"
#include "update/typing_content.h"
#include "update/update_check.h"
#include "update/update_install.h"

namespace port::update {
UpdateCheck::UpdateCheck() {}
void UpdateCheck::Start(std::string) {}  // NOLINT(performance-unnecessary-value-param): same signature as the real UpdateCheck::Start
std::string UpdateCheck::TakeAvailable() { return {}; }
bool StartUpdate(const std::string&, std::string* e) { if (e) *e = "updates are not part of this build"; return false; }
Recovery RecoverInterruptedUpdate(std::string*) { return Recovery::None; }
bool EnsureTypingContent(const std::string&, std::string*) { return true; }
bool EnsureNaomiContent(const std::string&, std::string*) { return true; }
bool EnsureNaomiAudioContent(const std::string&, std::string*) { return true; }
}  // namespace port::update
