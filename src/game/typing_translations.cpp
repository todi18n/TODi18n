#include "game/typing_translations.h"
#include <algorithm>
#include <set>
#include "game/json_mini.h"
#include "game/typing_words.h"

namespace game {
namespace {
void Say(std::vector<std::string>& problems, std::string message) {
    if (message.size() > 240) {   // a hostile file can name a key of any length: cut, never inside a UTF-8 character
        size_t cut = 237;
        while (cut > 0 && (static_cast<unsigned char>(message[cut]) & 0xC0) == 0x80) --cut;
        message.resize(cut);
        message += "...";
    }
    if (problems.size() < 40) problems.push_back(std::move(message));
    else if (problems.size() == 40) problems.push_back("...");
}
}  // namespace

std::string TranslationsToJson(const UserTranslations& t) {
    Json root = Json::Object();
    root.object.push_back({"format", Json::String("todi18n-translations")});
    root.object.push_back({"version", Json::Int(1)});
    root.object.push_back({"language", Json::String(t.language)});
    if (!t.keys.empty()) {
        Json keys = Json::Array();
        for (const auto& k : t.keys) {
            Json one = Json::Object();
            one.object.push_back({"name", Json::String(k.name)});
            one.object.push_back({"bank", Json::String(k.bank)});
            keys.array.push_back(std::move(one));
        }
        root.object.push_back({"keys", std::move(keys)});
    }
    Json list = Json::Array();
    for (const auto& r : t.translations) {
        Json one = Json::Object();
        one.object.push_back({"key", Json::String(r.key)});
        one.object.push_back({"text", Json::String(r.text)});
        if (r.measure >= 0) one.object.push_back({"measure", Json::Int(r.measure)});
        if (r.flags >= 0) one.object.push_back({"flags", Json::Int(r.flags)});
        if (!r.symbols.empty()) {
            Json syms = Json::Array();
            for (const auto& s : r.symbols) syms.array.push_back(Json::String(s));
            one.object.push_back({"symbols", std::move(syms)});
        }
        list.array.push_back(std::move(one));
    }
    root.object.push_back({"translations", std::move(list)});
    return JsonWrite(root);
}

bool TranslationsFromJson(std::string_view json, UserTranslations& out, std::vector<std::string>& problems) {
    out = {};
    if (json.size() > kTranslationsMaxFileBytes) { Say(problems, "error: the file is larger than the allowed size"); return false; }
    Json root;
    std::string error;
    if (!JsonParse(json, root, error)) { Say(problems, "error: " + error); return false; }
    bool ok = true;
    auto fail = [&](std::string message) { Say(problems, "error: " + std::move(message)); ok = false; };
    const Json* format = root.Find("format");
    const Json* version = root.Find("version");
    const Json* language = root.Find("language");
    if (root.type != Json::Type::Object || !format || format->string != "todi18n-translations" || !version || version->integer != 1) {
        fail("not a todi18n translations file (format \"todi18n-translations\", version 1)");
        return false;
    }
    if (!language || language->type != Json::Type::String || language->string.empty()) { fail("\"language\" is missing"); return false; }
    out.language = language->string;
    for (const auto& [name, value] : root.object) {
        (void)value;
        if (name != "format" && name != "version" && name != "language" && name != "keys" && name != "translations") fail("unknown key \"" + name + "\"");
    }
    std::set<std::string> local;
    if (const Json* keys = root.Find("keys")) {
        if (keys->type != Json::Type::Array) fail("\"keys\" must be a list");
        else for (size_t i = 0; i < keys->array.size(); ++i) {
            const Json& one = keys->array[i];
            const Json* name = one.type == Json::Type::Object ? one.Find("name") : nullptr;
            const Json* bank = one.type == Json::Type::Object ? one.Find("bank") : nullptr;
            const std::string where = "keys[" + std::to_string(i) + "]";
            if (!name || !bank || name->type != Json::Type::String || bank->type != Json::Type::String || bank->string.empty()) { fail(where + " needs \"name\" and \"bank\""); continue; }
            const auto parsed = TypingKeyParse(name->string);
            if (parsed.kind != TypingKeyKind::Local || parsed.language != out.language) { fail(where + ": \"" + name->string + "\" is not a local key of " + out.language); continue; }
            if (!local.insert(name->string).second) { fail(where + ": \"" + name->string + "\" is defined twice"); continue; }
            out.keys.push_back({name->string, bank->string});
        }
    }
    const Json* list = root.Find("translations");
    if (!list || list->type != Json::Type::Array) { fail("\"translations\" must be a list"); return false; }
    std::set<std::string> seen;
    for (size_t i = 0; i < list->array.size(); ++i) {
        const Json& one = list->array[i];
        const std::string where = "translations[" + std::to_string(i) + "]";
        if (one.type != Json::Type::Object) { fail(where + " must be an object"); continue; }
        KeyedTranslation r;
        bool good = true;
        for (const auto& [name, value] : one.object) {
            if (name == "key" && value.type == Json::Type::String) r.key = value.string;
            else if (name == "text" && value.type == Json::Type::String) r.text = value.string;
            else if ((name == "measure" || name == "flags") && value.type == Json::Type::Int && value.integer >= 0 && value.integer <= 65535) (name == "measure" ? r.measure : r.flags) = int(value.integer);
            else if (name == "symbols" && value.type == Json::Type::Array && !value.array.empty()) {
                for (const auto& s : value.array) {
                    DictSymbol check;
                    if (s.type != Json::Type::String || !DictionaryParseSymbol(s.string, check)) { good = false; fail(where + ": symbols must be a list of \"symbol:start:end\" strings"); break; }
                    r.symbols.push_back(s.string);
                }
            } else { good = false; fail(where + " has an unusable \"" + name + "\""); }
        }
        if (!good) continue;
        if (r.text.empty()) { fail(where + " has no \"text\""); continue; }
        const auto parsed = TypingKeyParse(r.key);
        if (parsed.kind == TypingKeyKind::Invalid) { fail(where + ": \"" + r.key + "\" is not a key name"); continue; }
        if (parsed.kind == TypingKeyKind::Local && !local.count(r.key)) { fail(where + ": the local key \"" + r.key + "\" is not defined in \"keys\""); continue; }
        if (parsed.kind == TypingKeyKind::Pack && parsed.language != out.language) { fail(where + ": \"" + r.key + "\" belongs to another language"); continue; }
        if (!seen.insert(r.key).second) { fail(where + ": the key \"" + r.key + "\" appears twice"); continue; }
        out.translations.push_back(std::move(r));
    }
    for (const auto& k : out.keys) {
        const bool used = std::any_of(out.translations.begin(), out.translations.end(), [&](const KeyedTranslation& r) { return r.key == k.name; });
        if (!used) fail("the local key \"" + k.name + "\" has no translation");
    }
    return ok;
}

bool ResolveBank(std::string_view bank, const UserTranslations& user, const TypingKeys& keys, ResolvedBank& out, std::vector<std::string>& problems) {
    out = {};
    const std::string code(TypingLanguageCode());
    const std::string_view keyCode = code;   // "" is the built-in English: the English keys
    const auto english = TypingEnglishWords(bank);
    if (english.empty()) { Say(problems, "error: unknown bank " + std::string(bank)); return false; }
    const bool pool = DictionaryBankGrows(bank);
    const bool builtinEnglish = code.empty();
    const auto own = builtinEnglish ? std::span<const TypingWordRecord>{} : TypingLanguageShippedBank(bank);
    const bool shipped = !own.empty() && !TypingLanguageBankPlaceholder(bank);
    const auto base = shipped ? own : english;
    const TypingKeyList* list = keys.For(keyCode, bank);
    if (!list || list->keys.size() != base.size()) {
        Say(problems, "error: bank " + std::string(bank) + " has " + std::to_string(base.size()) + " words, the registry " + std::to_string(list ? list->keys.size() : 0) + " keys");
        return false;
    }
    std::map<std::string, const KeyedTranslation*, std::less<>> by;
    for (const auto& r : user.translations) by.emplace(r.key, &r);
    std::set<std::string> used;
    auto build = [&](const KeyedTranslation& r, const TypingWordRecord* word, bool added, TypingOverrideRecord& rec) {
        std::string cells, problem;
        if (!DictionaryTextToCells(r.text, cells, problem) || cells.empty() || cells.size() > kDictionaryMaxTextCells) {
            Say(problems, "error: " + r.key + ": " + (problem.empty() ? "the text must have 1.." + std::to_string(kDictionaryMaxTextCells) + " characters" : problem) + "; left out");
            return false;
        }
        std::vector<DictSymbol> symbols;
        for (const auto& s : r.symbols) { DictSymbol sy; DictionaryParseSymbol(s, sy); symbols.push_back(sy); }
        rec.text = cells;
        rec.added = added;
        rec.measure = uint16_t(r.measure >= 0 ? r.measure : word ? std::clamp(DictionaryMeasure(cells) + int(word->measure) - DictionaryMeasure(word->text), 1, 65535) : DictionaryMeasure(cells));
        rec.flags = uint16_t(r.flags >= 0 ? r.flags : word ? word->flags : 0);
        if (!symbols.empty()) {
            if (!DictionarySpans(symbols, cells, rec.spans, problem)) { Say(problems, "error: " + r.key + ": " + problem + "; left out"); return false; }
        } else if (const auto kept = TypingLanguageShippedAksharas(cells); !kept.empty()) rec.spans.assign(kept.begin(), kept.end());
        return true;
    };
    for (size_t i = 0; i < base.size(); ++i) {
        const std::string& key = list->keys[i];
        TypingOverrideRecord rec{base[i].measure, base[i].flags, std::string(base[i].text), {}, false};
        const auto spans = TypingLanguageShippedAksharas(base[i].text);
        rec.spans.assign(spans.begin(), spans.end());
        bool translated = builtinEnglish || shipped;
        if (const auto at = by.find(key); at != by.end()) {
            used.insert(key);
            TypingOverrideRecord changed;
            if (build(*at->second, &base[i], false, changed)) { rec = std::move(changed); translated = true; }
            else if (!pool) {}   // a fixed bank keeps its word
        }
        out.records.push_back(std::move(rec));
        out.keys.push_back(key);
        out.translated.push_back(translated);
    }
    if (pool) {
        for (const auto& def : user.keys) {
            if (def.bank != bank) continue;
            const auto at = by.find(def.name);
            if (at == by.end()) continue;
            used.insert(def.name);
            TypingOverrideRecord rec;
            if (!build(*at->second, nullptr, true, rec)) continue;
            out.records.push_back(std::move(rec));
            out.keys.push_back(def.name);
            out.translated.push_back(true);
        }
        if (out.records.size() > kDictionaryMaxPoolEntries) { Say(problems, "error: bank " + std::string(bank) + " has more than " + std::to_string(kDictionaryMaxPoolEntries) + " entries"); return false; }
        if (bank.rfind("Z000", 0) == 0) {   // sorted by measure, equal measures keep their order
            std::vector<size_t> order(out.records.size());
            for (size_t i = 0; i < order.size(); ++i) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return out.records[a].measure < out.records[b].measure; });
            ResolvedBank sorted;
            for (const size_t i : order) {
                sorted.records.push_back(std::move(out.records[i]));
                sorted.keys.push_back(std::move(out.keys[i]));
                sorted.translated.push_back(out.translated[i]);
            }
            out = std::move(sorted);
        }
    }
    for (const auto& r : user.translations) {   // records for this bank that found no word
        const auto name = TypingKeyParse(r.key);
        const bool mine = name.kind == TypingKeyKind::Local ? std::any_of(user.keys.begin(), user.keys.end(), [&](const LocalKeyDefinition& d) { return d.name == r.key && d.bank == bank; })
                                                            : name.bank == bank;
        if (!mine || used.count(r.key)) continue;
        if (name.kind == TypingKeyKind::Local && !pool) Say(problems, "error: " + r.key + ": only a pool can have words of its own; left out");
        else if (keys.Retired(keyCode, r.key)) Say(problems, "warning: " + r.key + " was retired; its translation is not used");
        else if (name.kind != TypingKeyKind::Local) Say(problems, "warning: " + r.key + " is not a key of this language's " + std::string(bank) + "; left out");
    }
    return true;
}

}  // namespace game
