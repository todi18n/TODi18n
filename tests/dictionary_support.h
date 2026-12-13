#pragma once
// Test helper: the active language's banks as plain records (what a test wants to read and change), applied back as records by key.
#include <map>
#include <string>
#include <vector>
#include "game/typing_dictionary.h"
#include "game/typing_translations.h"

namespace game {
struct TestBanks {
    std::map<std::string, std::vector<DictRecord>> banks;
};

// Every bank of the game as the active language plays it now (English text for banks the pack lacks), Unicode text and symbols.
inline TestBanks ExportAll() {
    TestBanks out;
    for (const auto& name : DictionaryAllBanks()) {
        const size_t n = DictionaryBankSize(name);
        if (!n) continue;
        auto& list = out.banks[name];
        for (size_t i = 0; i < n; ++i) { DictRecord r; DictionaryEntry(name, i, r); list.push_back(std::move(r)); }
    }
    return out;
}

inline bool SameRecord(const DictRecord& a, const DictRecord& b) {
    if (a.text != b.text || a.symbols.size() != b.symbols.size()) return false;
    for (size_t i = 0; i < a.symbols.size(); ++i)
        if (a.symbols[i].cp != b.symbols[i].cp || a.symbols[i].start != b.symbols[i].start || a.symbols[i].end != b.symbols[i].end) return false;
    return true;
}

// Makes the banks of `want` the active language's: an entry that differs from what is played now becomes a record (by position in a bank
// of the same size, in a pool beyond it a word of the user's own); the other entries are left alone. False with the messages in `problems`.
// With `everyEntry` each entry of a bank in `want` gets a record (a whole bank translated), also one that says what is played now.
inline bool ApplyBanks(const TestBanks& want, std::vector<std::string>& problems, bool everyEntry = false) {
    UserTranslations user = DictionaryUserTranslations();
    int local = 0;
    for (const auto& [bank, records] : want.banks) {
        const size_t n = DictionaryBankSize(bank);
        for (size_t i = 0; i < records.size(); ++i) {
            DictRecord now;
            const bool have = i < n && DictionaryEntry(bank, i, now);
            if (have && !everyEntry && SameRecord(now, records[i])) continue;
            KeyedTranslation t;
            t.text = records[i].text;
            for (const auto& sy : records[i].symbols) t.symbols.push_back(DictionarySymbolString(sy));
            if (have) t.key = DictionaryEntryKey(bank, i);
            else {
                t.key = user.language + ":t" + std::to_string(local++);
                user.keys.push_back({t.key, bank});
            }
            bool found = false;
            for (auto& r : user.translations) if (r.key == t.key) { r = t; found = true; }
            if (!found) user.translations.push_back(t);
        }
    }
    return DictionaryApplyTranslations(user, false, problems, nullptr);
}
}  // namespace game
