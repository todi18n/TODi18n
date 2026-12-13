#pragma once
// Dictionary keys (docs/DICTIONARY-KEYS.md): the stable identity of every word of every bank. Read-only data:
//  - lang/keys.json, the registry made by tools/make_key_registry.py: a key per English entry (`SHORT.0014`), in the English order;
//  - lang/LANG.keys, the keys of the pool words a language pack ships (`vi.Z000L010.0007`), in the pack's order;
//  - local keys the user's file defines for words the user added (`de:7f3a`), not read here.
// Nothing in the game reads keys yet; the dictionary will resolve a bank for a language through them.
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace game {

// The keys of one bank, in order. `retired` names are no longer in the bank but still taken (never reused; a user file may still hold them).
struct TypingKeyList {
    bool pool = false;                    // a bank the user can add to (Z000*, the built-in lists); false: fixed, order and count of English
    std::vector<std::string> keys;
    std::vector<std::string> retired;
};

enum class TypingKeyKind { Invalid, English, Pack, Local };
struct TypingKeyName {
    TypingKeyKind kind = TypingKeyKind::Invalid;
    std::string language;                 // Pack and Local: the language code
    std::string bank;                     // English and Pack: the bank
};
// Reads the form of a key name: `SHORT.0014`, `vi.Z000L010.0007`, `de:7f3a`. Does not ask whether the key exists.
TypingKeyName TypingKeyParse(std::string_view key);

class TypingKeys {
public:
    // Reads lang/keys.json from `directory` (once; false with `problem` if unreadable or malformed).
    bool LoadRegistry(const std::string& directory, std::string& problem);
    // Reads lang/CODE.keys; true also when the pack has none (English packs, nothing shipped): then Pack() is null.
    bool LoadPack(const std::string& directory, std::string_view code, std::string& problem);

    const TypingKeyList* English(std::string_view bank) const;
    const TypingKeyList* Pack(std::string_view code, std::string_view bank) const;
    // The key list a language uses for `bank`: its pack's when the pack ships that pool, else the English one; null for an unknown bank.
    const TypingKeyList* For(std::string_view code, std::string_view bank) const;
    // The key of entry `index` of `bank` for the language, "" if there is none.
    std::string KeyOf(std::string_view code, std::string_view bank, size_t index) const;
    // The index of `key` in its bank's list for the language, -1 if the key is not one of the language's active keys.
    int IndexOf(std::string_view code, std::string_view bank, std::string_view key) const;
    // True for a key of the registry or of the language's pack that was retired (a name that must stay unused).
    bool Retired(std::string_view code, std::string_view key) const;

    bool RegistryLoaded() const { return registryLoaded_; }

private:
    bool registryLoaded_ = false;
    std::map<std::string, TypingKeyList, std::less<>> english_;
    std::map<std::string, std::map<std::string, TypingKeyList, std::less<>>, std::less<>> packs_;
};

}  // namespace game
