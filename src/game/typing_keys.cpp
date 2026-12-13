#include "game/typing_keys.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "game/json_mini.h"

namespace game {
namespace {
bool ReadAll(const std::filesystem::path& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream s;
    s << f.rdbuf();
    out = s.str();
    return true;
}

bool IsCounter(std::string_view s) { return !s.empty() && s.size() <= 9 && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }

// {"banks": {NAME: {"kind", "keys": [[key, text]...], "retired": [[key, text]...]}}} -> lists; the key of every entry starts with `prefix`.
bool ReadBanks(const std::string& text, std::string_view format, std::string_view prefix, std::string_view language,
               std::map<std::string, TypingKeyList, std::less<>>& out, std::string& problem) {
    Json root;
    std::string error;
    if (!JsonParse(text, root, error)) { problem = error; return false; }
    const Json* f = root.Find("format");
    const Json* v = root.Find("version");
    const Json* banks = root.Find("banks");
    if (root.type != Json::Type::Object || !f || f->string != format || !v || v->integer != 1 || !banks || banks->type != Json::Type::Object) {
        problem = "not a version 1 " + std::string(format) + " file";
        return false;
    }
    if (!language.empty()) {
        const Json* l = root.Find("language");
        if (!l || l->string != language) { problem = "the file is for another language"; return false; }
    }
    auto names = [&](const Json* list, const std::string& bank, std::vector<std::string>& into) {
        if (!list || list->type != Json::Type::Array) return false;
        for (const auto& pair : list->array) {
            if (pair.type != Json::Type::Array || pair.array.size() != 2 || pair.array[0].type != Json::Type::String) return false;
            const std::string& key = pair.array[0].string;
            const std::string want = std::string(prefix) + bank + ".";
            if (key.compare(0, want.size(), want) != 0 || !IsCounter(std::string_view(key).substr(want.size()))) return false;
            into.push_back(key);
        }
        return true;
    };
    for (const auto& [bank, body] : banks->object) {
        const Json* kind = body.Find("kind");
        TypingKeyList list;
        if (!kind || (kind->string != "pool" && kind->string != "fixed") || !names(body.Find("keys"), bank, list.keys) || !names(body.Find("retired"), bank, list.retired)) {
            problem = "bank " + bank + " is malformed";
            return false;
        }
        list.pool = kind->string == "pool";
        std::vector<std::string> all = list.keys;
        all.insert(all.end(), list.retired.begin(), list.retired.end());
        std::sort(all.begin(), all.end());
        if (std::adjacent_find(all.begin(), all.end()) != all.end()) { problem = "bank " + bank + " has a key twice"; return false; }
        out.emplace(bank, std::move(list));
    }
    return true;
}
}  // namespace

TypingKeyName TypingKeyParse(std::string_view key) {
    TypingKeyName name;
    if (const size_t colon = key.find(':'); colon != std::string_view::npos) {   // de:7f3a
        const std::string_view code = key.substr(0, colon), id = key.substr(colon + 1);
        if (code.empty() || id.empty() || code.find('.') != std::string_view::npos || id.find_first_of(".:") != std::string_view::npos) return name;
        name.kind = TypingKeyKind::Local;
        name.language = std::string(code);
        return name;
    }
    const size_t last = key.rfind('.');
    if (last == std::string_view::npos || !IsCounter(key.substr(last + 1))) return name;
    const std::string_view head = key.substr(0, last);
    if (const size_t dot = head.find('.'); dot == std::string_view::npos) {   // SHORT.0014
        if (head.empty()) return name;
        name.kind = TypingKeyKind::English;
        name.bank = std::string(head);
    } else {                                                                     // vi.Z000L010.0007
        const std::string_view code = head.substr(0, dot), bank = head.substr(dot + 1);
        if (code.empty() || bank.empty() || bank.find('.') != std::string_view::npos) return name;
        name.kind = TypingKeyKind::Pack;
        name.language = std::string(code);
        name.bank = std::string(bank);
    }
    return name;
}

bool TypingKeys::LoadRegistry(const std::string& directory, std::string& problem) {
    if (registryLoaded_) return true;
    std::string text;
    if (!ReadAll(std::filesystem::path(directory) / "keys.json", text)) { problem = "keys.json cannot be read"; return false; }
    std::map<std::string, TypingKeyList, std::less<>> banks;
    if (!ReadBanks(text, "todi18n-keys", "", "", banks, problem)) { problem = "keys.json: " + problem; return false; }
    english_ = std::move(banks);
    registryLoaded_ = true;
    return true;
}

bool TypingKeys::LoadPack(const std::string& directory, std::string_view code, std::string& problem) {
    if (packs_.count(code)) return true;
    if (code.empty() || code.find_first_of("/\\.") != std::string_view::npos) { problem = "bad language code"; return false; }
    std::string text;
    auto& slot = packs_[std::string(code)];
    if (!ReadAll(std::filesystem::path(directory) / (std::string(code) + ".keys"), text)) return true;   // no pack keys: English words only
    if (!ReadBanks(text, "todi18n-pack-keys", std::string(code) + ".", code, slot, problem)) {
        slot.clear();
        problem = std::string(code) + ".keys: " + problem;
        return false;
    }
    return true;
}

const TypingKeyList* TypingKeys::English(std::string_view bank) const {
    const auto at = english_.find(bank);
    return at == english_.end() ? nullptr : &at->second;
}

const TypingKeyList* TypingKeys::Pack(std::string_view code, std::string_view bank) const {
    const auto pack = packs_.find(code);
    if (pack == packs_.end()) return nullptr;
    const auto at = pack->second.find(bank);
    return at == pack->second.end() || at->second.keys.empty() ? nullptr : &at->second;
}

const TypingKeyList* TypingKeys::For(std::string_view code, std::string_view bank) const {
    if (const auto* own = Pack(code, bank)) return own;
    return English(bank);
}

std::string TypingKeys::KeyOf(std::string_view code, std::string_view bank, size_t index) const {
    const auto* list = For(code, bank);
    return list && index < list->keys.size() ? list->keys[index] : std::string();
}

int TypingKeys::IndexOf(std::string_view code, std::string_view bank, std::string_view key) const {
    const auto* list = For(code, bank);
    if (!list) return -1;
    const auto at = std::find(list->keys.begin(), list->keys.end(), key);
    return at == list->keys.end() ? -1 : int(at - list->keys.begin());
}

bool TypingKeys::Retired(std::string_view code, std::string_view key) const {
    const TypingKeyName name = TypingKeyParse(key);
    const TypingKeyList* list = name.kind == TypingKeyKind::English ? English(name.bank)
                              : name.kind == TypingKeyKind::Pack && name.language == code ? Pack(code, name.bank) : nullptr;
    return list && std::find(list->retired.begin(), list->retired.end(), key) != list->retired.end();
}

}  // namespace game
