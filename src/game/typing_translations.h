#pragma once
// The user's translations by key (docs/DICTIONARY-KEYS.md): a sparse list, one record per key the user changed or added, and the
// resolver that builds a bank of the active language from the pack's (or English) words and those records.
// Not wired into the editor and the game yet (typing_dictionary.h still has the whole-bank overrides).
#include <string>
#include <string_view>
#include <vector>
#include "game/typing_dictionary.h"
#include "game/typing_keys.h"
#include "game/typing_language.h"

namespace game {

// One key in one language. Text is Unicode (NFC when it is read); `symbols` are "symbol:start:end" strings as in the dictionary files.
struct KeyedTranslation {
    std::string key;
    std::string text;
    int measure = -1, flags = -1;       // -1: absent (computed / kept from the word it replaces)
    std::vector<std::string> symbols;   // empty: the shipped symbols stay (reference-line languages)
};
// A key the user made for a word of their own (a pool only): `de:7f3a`, language prefix and random suffix, defined in the file itself.
struct LocalKeyDefinition { std::string name, bank; };
struct UserTranslations {
    std::string language;               // lang/ code ("en-GB" for the built-in English)
    std::vector<LocalKeyDefinition> keys;
    std::vector<KeyedTranslation> translations;
};

constexpr size_t kTranslationsMaxFileBytes = 4 << 20;

// JSON: {"format": "todi18n-translations", "version": 1, "language": "de", "keys": [{"name", "bank"}], "translations": [{"key", "text", "measure", "flags", "symbols"}]}
std::string TranslationsToJson(const UserTranslations& t);
// Strict parse and the structure rules: known format, key names of a valid form, no key twice, a local key of this language
// and defined before use, text not empty. Knows nothing of banks or words (ResolveBank does). False with messages in `problems`.
bool TranslationsFromJson(std::string_view json, UserTranslations& out, std::vector<std::string>& problems);

// A bank of the ACTIVE language resolved with the user's translations; `keys` is the key list of TypingKeys for the language.
struct ResolvedBank {
    std::vector<TypingOverrideRecord> records;   // the bank as the game plays it (cell text, spans); `added` marks local keys
    std::vector<std::string> keys;               // the key of every record
    std::vector<bool> translated;                // per record: the pack ships it or the user has a record for it
};
// Rules: a fixed bank has the pack's words (or English) in English order, one per registry key; a pool has the pack's words (or, if the
// pack does not ship it, the English words) and the user's local keys; a user record replaces the word of its key; Z000 pools are kept
// sorted by measure. Problems that do not stop the bank are listed in `problems` and the record is left out: "error: KEY: ..." for a text or
// symbols the language cannot take, "warning: ..." for a record of a retired or unknown key; false only if the bank cannot be built at all (unknown bank, keys missing).
bool ResolveBank(std::string_view bank, const UserTranslations& user, const TypingKeys& keys, ResolvedBank& out, std::vector<std::string>& problems);

// ---- the active language (typing_dictionary.cpp)
// The key of entry `index` of a bank as the game plays it for the active language ("" if there is none or the keys cannot be read).
std::string DictionaryEntryKey(std::string_view bank, size_t index);
// A copy of the active language's records.
UserTranslations DictionaryUserTranslations();
// Validates `file` for the active language and installs it, all or nothing: `replaceAll` makes it the whole of the user's records,
// otherwise its records replace those of the banks it names (an import). Messages in `problems`; `banks` the number of banks installed.
// Does not write the user's file (DictionarySaveUser).
bool DictionaryApplyTranslations(const UserTranslations& file, bool replaceAll, std::vector<std::string>& problems, int* banks);

}  // namespace game
