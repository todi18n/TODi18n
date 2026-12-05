#include "game/typing_dictionary.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include "game/json_mini.h"
#include "game/string_join.h"
#include "game/typing_language.h"
#include "game/typing_names.h"
#include "game/typing_words.h"

namespace game {
namespace {
std::string g_prefix;

void Utf8(std::string& out, char32_t cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
}

// Problem messages quote text from the file (bank names, keys, entries). A file must not be able to make them huge: the strip
// message is laid out on every frame, and a million messages are a memory bill. Each message is cut to 200 bytes (on a
// character boundary) and only the first 50 are kept.
constexpr size_t kProblemMaxBytes = 200, kProblemMaxCount = 50;
void AddProblem(std::vector<std::string>& problems, std::string message) {
    if (problems.size() >= kProblemMaxCount) return;
    if (message.size() > kProblemMaxBytes) {
        size_t cut = kProblemMaxBytes;
        while (cut > 0 && (static_cast<unsigned char>(message[cut]) & 0xC0) == 0x80) --cut;
        message.resize(cut);
        message += "...";
    }
    problems.push_back(std::move(message));
}

std::string ActiveCode() {
    const auto code = TypingLanguageCode();
    return code.empty() ? "en-GB" : std::string(code);
}

std::string ActiveName() {
    const auto code = TypingLanguageCode();
    if (code.empty()) return "English (UK)";
    for (const auto& info : TypingLanguagesInstalled()) if (info.code == code) return info.menu;
    return std::string(code);
}

// Per-character weights fitted to the original (todi18n tools/todwords.py).
int Weight(char c) {
    static const char* const kSymbols = " ',./-!\"():?&@#$%*";
    static const int kSymbolWeights[] = {2, 8, 10, 10, 10, 11, 12, 12, 12, 12, 12, 12, 13, 13, 14, 14, 14, 14};
    static const int kDigits[] = {10, 9, 10, 10, 11, 12, 12, 11, 11, 10};
    static const int kLetters[] = {3, 4, 5, 4, 4, 4, 4, 3, 4, 4, 4, 4, 5, 5, 4, 6, 6, 4, 3, 3, 4, 5, 4, 5, 4, 5};
    if (c >= '0' && c <= '9') return kDigits[c - '0'];
    if (c >= 'a' && c <= 'z') return kLetters[c - 'a'];
    if (c >= 'A' && c <= 'Z') return kLetters[c - 'A'];
    for (size_t i = 0; kSymbols[i]; ++i) if (kSymbols[i] == c) return kSymbolWeights[i];
    return 4;
}

// The letter a cell stands for. Scripts with joined shapes (and caseless ones) also store a letter as the other-case cell of
// its own cell: that is the same letter.
const TypingLetter* CellLetter(char c) {
    if (const auto* letter = TypingLanguageLetter(c)) return letter;
    if (c >= 'a' && c <= 'z') return TypingLanguageLetter(char(c - 32));
    if (c >= 'A' && c <= 'Z') return TypingLanguageLetter(char(c + 32));
    return nullptr;
}

bool ValidUtf8(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        char32_t cp;
        const size_t n = NameDecode(s, i, cp);
        if (!n) return false;
        i += n;
    }
    return true;
}

// Glyph <-> code point of the active language's symbols (the atlas map, typing_language.h).
char32_t SymbolOfGlyph(int glyph) { return TypingLanguageGlyphSymbol(glyph); }
int GlyphOfSymbol(char32_t cp) { return TypingLanguageSymbolGlyph(cp); }

std::vector<DictSymbol> SymbolsOf(std::string_view cells) {
    std::vector<DictSymbol> out;
    for (const auto& a : TypingLanguageAksharas(cells)) {
        const char32_t cp = SymbolOfGlyph(a.glyph);
        if (!cp) return {};   // a glyph without a code point (the whole word is kept as shipped)
        out.push_back({cp, a.start, a.end < 0 ? int(cells.size()) : a.end});
    }
    return out;
}


// Checks "symbol:start:end" stretches against the text length and the active language's glyphs; fills glyph spans.
bool SymbolsToSpans(const std::vector<DictSymbol>& symbols, size_t cells, std::vector<TypingAkshara>& spans, std::string& problem) {
    spans.clear();
    int at = 0;
    for (const auto& sy : symbols) {
        std::string shown;
        Utf8(shown, sy.cp);
        const int glyph = GlyphOfSymbol(sy.cp);
        if (glyph < 0) { problem = "the symbol '" + shown + "' is not available in this language"; return false; }
        if (sy.start != at || sy.end <= sy.start || size_t(sy.end) > cells) { problem = "the symbols do not follow each other over the text"; return false; }
        spans.push_back({glyph, sy.start, sy.end});
        at = sy.end;
    }
    if (size_t(at) != cells) { problem = "the symbols do not cover the whole text"; return false; }
    return true;
}

// ---- splitting symbols over a reading
struct KanaRow { const char* kana; const char* romaji; };   // hiragana syllable(s) and the romaji spellings ('/'-separated)
constexpr KanaRow kKana[] = {
    {"あ", "a"}, {"い", "i"}, {"う", "u"}, {"え", "e"}, {"お", "o"},
    {"か", "ka"}, {"き", "ki"}, {"く", "ku"}, {"け", "ke"}, {"こ", "ko"},
    {"さ", "sa"}, {"し", "shi/si"}, {"す", "su"}, {"せ", "se"}, {"そ", "so"},
    {"た", "ta"}, {"ち", "chi/ti"}, {"つ", "tsu/tu"}, {"て", "te"}, {"と", "to"},
    {"な", "na"}, {"に", "ni"}, {"ぬ", "nu"}, {"ね", "ne"}, {"の", "no"},
    {"は", "ha/wa"}, {"ひ", "hi"}, {"ふ", "fu/hu"}, {"へ", "he/e"}, {"ほ", "ho"},
    {"ま", "ma"}, {"み", "mi"}, {"む", "mu"}, {"め", "me"}, {"も", "mo"},
    {"や", "ya"}, {"ゆ", "yu"}, {"よ", "yo"},
    {"ら", "ra"}, {"り", "ri"}, {"る", "ru"}, {"れ", "re"}, {"ろ", "ro"},
    {"わ", "wa"}, {"を", "wo/o"}, {"ん", "n"},
    {"が", "ga"}, {"ぎ", "gi"}, {"ぐ", "gu"}, {"げ", "ge"}, {"ご", "go"},
    {"ざ", "za"}, {"じ", "ji/zi"}, {"ず", "zu"}, {"ぜ", "ze"}, {"ぞ", "zo"},
    {"だ", "da"}, {"ぢ", "ji/di"}, {"づ", "zu/du"}, {"で", "de"}, {"ど", "do"},
    {"ば", "ba"}, {"び", "bi"}, {"ぶ", "bu"}, {"べ", "be"}, {"ぼ", "bo"},
    {"ぱ", "pa"}, {"ぴ", "pi"}, {"ぷ", "pu"}, {"ぺ", "pe"}, {"ぽ", "po"},
    {"ぁ", "a"}, {"ぃ", "i"}, {"ぅ", "u"}, {"ぇ", "e"}, {"ぉ", "o"},
    {"ゃ", "a"}, {"ゅ", "u"}, {"ょ", "o"}, {"っ", ""}, {"ー", ""},
};

// The spellings of a kana (hiragana or katakana) as the cells would hold them; empty: not a kana.
std::vector<std::string> KanaSpellings(char32_t cp) {
    if (cp >= 0x30A1 && cp <= 0x30F6) cp -= 0x60;   // katakana -> hiragana
    std::string utf;
    Utf8(utf, cp);
    for (const auto& row : kKana) if (utf == row.kana) {
        std::vector<std::string> out;
        const std::string all = row.romaji;
        for (size_t at = 0; at <= all.size();) {
            size_t end = all.find('/', at);
            if (end == std::string::npos) end = all.size();
            out.push_back(all.substr(at, end - at));
            at = end + 1;
        }
        return out;
    }
    return {};
}
bool IsSmallYa(char32_t cp) { cp = cp >= 0x30A1 && cp <= 0x30F6 ? cp - 0x60 : cp; return cp == 0x3083 || cp == 0x3085 || cp == 0x3087 || (cp >= 0x3041 && cp <= 0x3049 && (cp & 1)); }

struct Splitter {
    std::u32string_view symbols;
    std::string_view cells;
    std::vector<int> ends, best;
    int solutions = 0;
    bool anyUnknown = false;
    void Run(size_t sym, size_t pos) {
        if (solutions >= 2) return;
        if (sym == symbols.size()) {
            if (pos == cells.size()) { if (!solutions) best = ends; ++solutions; }
            return;
        }
        if (pos >= cells.size()) return;
        const char32_t cp = symbols[sym];
        const auto spellings = KanaSpellings(cp);
        const bool small = IsSmallYa(cp);
        if (cp == 0x3063 || cp == 0x30C3) {   // small tsu: the doubled consonant, one cell
            if (sym + 1 < symbols.size() && pos + 1 < cells.size() && cells[pos] == cells[pos + 1]) Take(sym, pos, 1);
            return;
        }
        if (cp == 0x30FC) { Take(sym, pos, 1); return; }   // long vowel mark: one cell
        if (small && sym > 0) {   // a small ya / yu / yo after a kana: the last vowel letter
            for (const auto& sp : spellings) if (pos + sp.size() <= cells.size() && cells.compare(pos, sp.size(), sp) == 0) Take(sym, pos, sp.size());
            return;   // (a small ya / yu / yo reads only its vowel: the "y" went to the symbol before)
        }
        if (!spellings.empty()) {
            const bool yoon = sym + 1 < symbols.size() && IsSmallYa(symbols[sym + 1]);
            for (const auto& sp : spellings) {
                std::string text = sp;
                if (yoon) {   // "ki" + small ya: this symbol reads "ky", the small one "a"
                    if (text.size() < 2) continue;
                    text.pop_back();
                    const char32_t next = symbols[sym + 1] >= 0x30A1 && symbols[sym + 1] <= 0x30F6 ? symbols[sym + 1] - 0x60 : symbols[sym + 1];
                    const bool ya = next == 0x3083 || next == 0x3085 || next == 0x3087;
                    if (ya && text.back() != 'h' && text != "j") text += 'y';
                }
                if (pos + text.size() <= cells.size() && cells.compare(pos, text.size(), text) == 0) Take(sym, pos, text.size());
            }
            if (cp == 0x3093 || cp == 0x30F3) {   // n written "nn" before a vowel / y
                if (pos + 2 <= cells.size() && cells[pos] == 'n' && cells[pos + 1] == 'n') Take(sym, pos, 2);
            }
            return;
        }
        // not a kana (hanzi, kanji): any stretch of cells, nearest to an even share first
        anyUnknown = true;
        const size_t left = symbols.size() - sym, rest = cells.size() - pos;
        if (rest < left) return;
        const int share = int((rest + left / 2) / left);
        std::vector<int> lens;
        for (int n = 1; n <= int(rest - (left - 1)); ++n) lens.push_back(n);
        std::stable_sort(lens.begin(), lens.end(), [&](int a, int b) { return std::abs(a - share) < std::abs(b - share); });
        for (const int n : lens) { Take(sym, pos, size_t(n)); if (left == 1) break; }
    }
    void Take(size_t sym, size_t pos, size_t n) {
        ends.push_back(int(pos + n));
        Run(sym + 1, pos + n);
        ends.pop_back();
    }
};

// The active language's current records of a bank, with user edits.
// What a bank is before any edit, as the editor sees it: the pack's words, or the English source for a bank the pack only has a placeholder for.
std::span<const TypingWordRecord> Baseline(std::string_view name) {
    return TypingLanguageBankPlaceholder(name) ? TypingEnglishWords(name) : TypingShippedWords(name);
}
std::span<const TypingWordRecord> Current(std::string_view name) {
    // A placeholder bank is words standing in for a translation: the editor starts from the English source, as for a bank the pack lacks.
    if (TypingLanguageBankPlaceholder(name) && !TypingLanguageHasOverride(TypingLanguageCode(), name)) return TypingEnglishWords(name);
    if (const auto words = TypingLanguageBank(name); !words.empty()) return words;
    return TypingShippedWords(name);
}

std::vector<std::string> AllBankNames() {
    // Every bank of the game for every language: what the pack does not ship is the built-in English text (the fallback).
    std::set<std::string> names;
    for (const auto& b : TypingWordBanks()) names.insert(std::string(b.name));
    for (const auto& b : TypingBuiltinBanks()) names.insert(std::string(b.name));
    for (auto& n : TypingLanguageShippedBankNames()) names.insert(std::move(n));
    for (auto& n : TypingLanguageOverrideBankNames(TypingLanguageCode())) names.insert(std::move(n));
    return {names.begin(), names.end()};
}

// What makes a record the same as another: its letters and the symbols over them (records of one text with other symbols are
// different words: zh pinyin with two hanzi).
std::string RecordKey(std::string_view cells, std::span<const TypingAkshara> spans) {
    std::string key = DictionaryCellsToText(cells);
    for (const auto& s : spans) key += '\x01' + std::to_string(s.glyph) + ':' + std::to_string(s.start) + ':' + std::to_string(s.end);
    return key;
}
// "街 jie" / "jie" for messages.
std::string Shown(std::string_view cells, std::span<const TypingAkshara> spans) {
    std::string out;
    for (const auto& s : spans) if (const char32_t cp = SymbolOfGlyph(s.glyph)) Utf8(out, cp);
    if (!out.empty()) out += ' ';
    return out + DictionaryCellsToText(cells);
}
// Repeated entries of a bank that grows (a word pool lists a word once). The shipped words may repeat themselves (US English
// has a few doubles); a file may keep as many of a repeat as the shipped bank has, no more. Returns the messages.
std::vector<std::string> RepeatedEntries(std::string_view bank, const std::vector<TypingOverrideRecord>& records) {
    std::map<std::string, int> allowed;
    for (const auto& w : Baseline(bank)) ++allowed[RecordKey(w.text, TypingLanguageAksharas(w.text))];
    std::map<std::string, std::vector<size_t>> seen;
    std::vector<std::string> out;
    for (size_t i = 0; i < records.size(); ++i) {
        const std::string key = RecordKey(records[i].text, records[i].spans);
        auto& at = seen[key];
        at.push_back(i);
        if (int(at.size()) > std::max(1, allowed[key]))
            out.push_back("bank " + std::string(bank) + " entry #" + std::to_string(i + 1) + " \"" + Shown(records[i].text, records[i].spans) +
                          "\" repeats entry #" + std::to_string(at.front() + 1) + " (a word may stand only once in this list)");
    }
    return out;
}

bool Same(std::span<const TypingWordRecord> a, const std::vector<TypingOverrideRecord>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].measure != b[i].measure || a[i].flags != b[i].flags || a[i].text.size() != b[i].text.size()) return false;
        else if (const auto shipped = TypingLanguageAksharas(a[i].text); shipped.empty() && !b[i].spans.empty() && DictionaryHasSymbols()) return false;   // symbols over a text the pack has none for (an English fallback word)
        else if (!shipped.empty() && !b[i].spans.empty() &&
                 (shipped.size() != b[i].spans.size() ||
                  !std::equal(shipped.begin(), shipped.end(), b[i].spans.begin(), [](const TypingAkshara& x, const TypingAkshara& y) {
                      return x.glyph == y.glyph && x.start == y.start && x.end == y.end; }))) return false;   // other symbols over the same letters
        else for (size_t k = 0; k < a[i].text.size(); ++k) {   // cells compare by letter: a joined shape equals its letter
            const char x = a[i].text[k], y = b[i].text[k];
            if (x != y && !(CellLetter(x) && CellLetter(x) == CellLetter(y))) return false;
        }
    return true;
}
}  // namespace

// ---- JSON

namespace {
// How a bank is written in the file. Roles are explicit in the structured banks, so the order of a list never changes what an
// answer is: quizzes keep the player's correct and wrong answers apart, surveys carry each answer's ending weight.
enum class Shape { Flat, Quiz, Survey };
constexpr size_t kQuizCorrect = 8, kSurveyAnswers = 3;
constexpr int kSurveyMaxWeight = 2;

Shape ShapeOf(std::string_view bank) {
    const auto* b = FindTypingWordBank(bank);
    return !b ? Shape::Flat : b->group == 3 ? Shape::Quiz : b->group == 8 ? Shape::Survey : Shape::Flat;
}

Json RecordJson(const DictRecord& r, const char* extraKey = nullptr, int extra = 0) {
    Json rec = Json::Object();
    rec.object.emplace_back("text", Json::String(r.text));
    if (r.measure >= 0) rec.object.emplace_back("measure", Json::Int(r.measure));
    if (r.english == 1) rec.object.emplace_back("english", Json::Bool(true));
    if (r.added == 1) rec.object.emplace_back("added", Json::Bool(true));
    if (extraKey) rec.object.emplace_back(extraKey, Json::Int(extra));
    if (!r.symbols.empty()) {   // "symbol:start:end" per symbol, the cells counted in the transliteration
        Json syms = Json::Array();
        for (const auto& sy : r.symbols) {
            std::string one;
            Utf8(one, sy.cp);
            syms.array.push_back(Json::String(one + ":" + std::to_string(sy.start) + ":" + std::to_string(sy.end)));
        }
        rec.object.emplace_back("symbols", std::move(syms));
    }
    return rec;
}
}  // namespace

std::string DictionaryToJson(const Dictionary& d) {
    Json root = Json::Object();
    root.object.emplace_back("format", Json::String("todi18n-dictionary"));
    root.object.emplace_back("version", Json::Int(1));
    root.object.emplace_back("language", Json::String(d.language));
    root.object.emplace_back("languageName", Json::String(d.languageName));
    if (!d.fallback.empty()) {   // the banks that are still the English text, for the reader of the file
        Json fb = Json::Array();
        for (const auto& name : d.fallback) fb.array.push_back(Json::String(name));
        root.object.emplace_back("fallback", std::move(fb));
    }
    Json banks = Json::Object();
    for (const auto& [name, records] : d.banks) {
        const Shape shape = ShapeOf(name);
        if (shape == Shape::Quiz && records.size() > 1 + kQuizCorrect) {
            Json quiz = Json::Object(), correct = Json::Array(), wrong = Json::Array();
            quiz.object.emplace_back("question", RecordJson(records[0]));
            for (size_t i = 1; i < records.size(); ++i) (i <= kQuizCorrect ? correct : wrong).array.push_back(RecordJson(records[i]));
            quiz.object.emplace_back("correct", std::move(correct));
            quiz.object.emplace_back("wrong", std::move(wrong));
            banks.object.emplace_back(name, std::move(quiz));
        } else if (shape == Shape::Survey && records.size() == 1 + kSurveyAnswers) {
            Json survey = Json::Object(), answers = Json::Array();
            survey.object.emplace_back("question", RecordJson(records[0]));
            for (size_t i = 1; i < records.size(); ++i) answers.array.push_back(RecordJson(records[i], "weight", std::max(0, records[i].flags)));
            survey.object.emplace_back("answers", std::move(answers));
            banks.object.emplace_back(name, std::move(survey));
        } else {
            Json list = Json::Array();
            for (const auto& r : records) list.array.push_back(RecordJson(r));
            banks.object.emplace_back(name, std::move(list));
        }
    }
    root.object.emplace_back("banks", std::move(banks));
    return JsonWrite(root);
}

bool DictionaryFromJson(std::string_view json, Dictionary& out, std::vector<std::string>& problems) {
    if (json.size() > kDictionaryMaxFileBytes) { AddProblem(problems, "error: file is larger than 4 MB"); return false; }
    Json root;
    std::string error;
    if (!JsonParse(json, root, error)) { AddProblem(problems, "error: not valid JSON (" + error + ")"); return false; }
    if (root.type != Json::Type::Object) { AddProblem(problems, "error: top level must be an object"); return false; }
    const Json* format = root.Find("format");
    if (!format || format->type != Json::Type::String || format->string != "todi18n-dictionary") {
        AddProblem(problems, "error: not a todi18n dictionary (\"format\" missing or different)");
        return false;
    }
    const Json* version = root.Find("version");
    if (!version || version->type != Json::Type::Int || version->integer != 1) {
        AddProblem(problems, "error: unknown version (this game reads version 1)");
        return false;
    }
    Dictionary d;
    const Json* language = root.Find("language");
    if (!language || language->type != Json::Type::String || language->string.empty()) { AddProblem(problems, "error: \"language\" missing"); return false; }
    d.language = language->string;
    if (const Json* n = root.Find("languageName"); n && n->type == Json::Type::String) d.languageName = n->string;
    if (const Json* fb = root.Find("fallback")) {
        if (fb->type != Json::Type::Array) { AddProblem(problems, "error: \"fallback\" must be a list of bank names"); return false; }
        for (const auto& one : fb->array) {
            if (one.type != Json::Type::String) { AddProblem(problems, "error: \"fallback\" must be a list of bank names"); return false; }
            d.fallback.push_back(one.string);
        }
    }
    const Json* banks = root.Find("banks");
    if (!banks || banks->type != Json::Type::Object) { AddProblem(problems, "error: \"banks\" must be an object"); return false; }
    bool ok = true;
    for (const auto& [name, value] : banks->object) {
        const Shape shape = ShapeOf(name);
        auto& records = d.banks[name];
        // One record: an object {"text", "measure"[, "weight"]} or just the text. `weight` only exists on survey answers.
        auto record = [&](const Json& item, const std::string& where, bool weight, int roleFlags) {
            DictRecord r;
            r.flags = roleFlags;
            if (item.type == Json::Type::String) r.text = item.string;
            else if (item.type == Json::Type::Object) {
                for (const auto& [key, v] : item.object) {
                    if (key == "text" || key == "measure" || key == "weight" || key == "symbols" || key == "added" || key == "english") continue;
                    if (key == "spans") { AddProblem(problems, Join({"warning: ", where, " has ", key, "; reference-line editing is not supported yet, ignored"})); continue; }
                    AddProblem(problems, Join({"error: ", where, " has the unknown key \"", key, "\"",
                                               key == "flags" ? " (roles are explicit now: quiz correct / wrong lists, survey answer weight)" : ""}));
                    ok = false;
                }
                const Json* text = item.Find("text");
                if (!text || text->type != Json::Type::String) { AddProblem(problems, "error: " + where + " has no \"text\""); ok = false; return; }
                r.text = text->string;
                if (const Json* v = item.Find("measure")) {
                    if (v->type != Json::Type::Int || v->integer < 0 || v->integer > 65535) { AddProblem(problems, "error: " + where + " measure must be 0..65535"); ok = false; return; }
                    r.measure = int(v->integer);
                }
                if (const Json* syms = item.Find("symbols")) {
                    bool good = syms->type == Json::Type::Array;
                    if (good) for (const auto& one : syms->array) {
                        DictSymbol sy;
                        const size_t c1 = one.type == Json::Type::String ? one.string.rfind(':') : std::string::npos;
                        const size_t c0 = c1 == std::string::npos || c1 == 0 ? std::string::npos : one.string.rfind(':', c1 - 1);
                        const bool shapeOk = c0 != std::string::npos && c0 != 0 && ValidUtf8(one.string.substr(0, c0));
                        const size_t used = shapeOk ? NameDecode(one.string, 0, sy.cp) : 0;   // c0 > 0 here, so a failed decode (0) differs from c0
                        if (!shapeOk || used != c0) { good = false; break; }
                        sy.start = std::atoi(one.string.c_str() + c0 + 1);
                        sy.end = std::atoi(one.string.c_str() + c1 + 1);
                        r.symbols.push_back(sy);
                    }
                    if (!good) { AddProblem(problems, "error: " + where + " symbols must be a list of \"symbol:start:end\" strings"); ok = false; return; }
                }
                if (const Json* v = item.Find("english")) {
                    if (v->type != Json::Type::Bool) { AddProblem(problems, "error: " + where + " \"english\" must be true or false"); ok = false; return; }
                    r.english = v->boolean ? 1 : 0;
                }
                if (const Json* v = item.Find("added")) {
                    if (v->type != Json::Type::Bool) { AddProblem(problems, "error: " + where + " \"added\" must be true or false"); ok = false; return; }
                    r.added = v->boolean ? 1 : 0;
                }
                const Json* w = item.Find("weight");
                if (weight) {
                    if (!w || w->type != Json::Type::Int || w->integer < 0 || w->integer > kSurveyMaxWeight) { AddProblem(problems, "error: " + where + " needs \"weight\" 0.." + std::to_string(kSurveyMaxWeight)); ok = false; return; }
                    r.flags = int(w->integer);
                } else if (w) { AddProblem(problems, "error: " + where + " has \"weight\", which only survey answers have"); ok = false; return; }
            } else { AddProblem(problems, "error: " + where + " must be an object or a string"); ok = false; return; }
            if (weight && item.type == Json::Type::String) { AddProblem(problems, "error: " + where + " needs \"weight\" 0.." + std::to_string(kSurveyMaxWeight) + " (use an object)"); ok = false; return; }
            if (!ValidUtf8(r.text)) { AddProblem(problems, "error: " + where + " is not valid UTF-8"); ok = false; return; }
            records.push_back(std::move(r));
        };
        auto list = [&](const Json* v, const std::string& where, size_t exactly, bool weight) {
            if (!v || v->type != Json::Type::Array) { AddProblem(problems, "error: " + where + " must be a list"); ok = false; return; }
            if (exactly && v->array.size() != exactly) { AddProblem(problems, "error: " + where + " must have " + std::to_string(exactly) + " entries, not " + std::to_string(v->array.size())); ok = false; return; }
            if (!exactly && v->array.empty()) { AddProblem(problems, "error: " + where + " must not be empty"); ok = false; return; }
            for (size_t i = 0; i < v->array.size(); ++i) record(v->array[i], where + " #" + std::to_string(i + 1), weight, -1);
        };
        if (shape == Shape::Flat) {
            if (value.type != Json::Type::Array) { AddProblem(problems, "error: bank " + name + " is not a list"); ok = false; continue; }
            for (size_t i = 0; i < value.array.size(); ++i) record(value.array[i], name + " #" + std::to_string(i + 1), false, -1);
            continue;
        }
        const char* kind = shape == Shape::Quiz ? "quiz" : "survey";
        if (value.type != Json::Type::Object) { AddProblem(problems, "error: bank " + name + " is a " + kind + " and must be an object (question + " + (shape == Shape::Quiz ? "correct + wrong" : "answers") + ")"); ok = false; continue; }
        for (const auto& [key, v] : value.object) {
            const bool known = key == "question" || (shape == Shape::Quiz ? key == "correct" || key == "wrong" : key == "answers");
            if (!known) { AddProblem(problems, Join({"error: bank ", name, " has the unknown key \"", key, "\""})); ok = false; }
        }
        const Json* question = value.Find("question");
        if (!question) { AddProblem(problems, "error: bank " + name + " has no \"question\""); ok = false; continue; }
        record(*question, name + " question", false, -1);
        if (shape == Shape::Quiz) {
            list(value.Find("correct"), name + " correct", kQuizCorrect, false);
            list(value.Find("wrong"), name + " wrong", 0, false);
        } else {
            list(value.Find("answers"), name + " answers", kSurveyAnswers, true);
        }
    }
    if (!ok) return false;
    out = std::move(d);
    return true;
}

// ---- cells

std::string DictionaryCellsToText(std::string_view cells) {
    std::string out;
    for (const char c : cells) {
        const auto* letter = CellLetter(c);
        if (letter) Utf8(out, letter->codepoint);
        else out += c;
    }
    return out;
}

bool DictionaryTextToCells(std::string_view utf8, std::string& cells, std::string& problem) {
    cells.clear();
    for (size_t i = 0; i < utf8.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(utf8, i, cp);
        if (!n) { problem = "invalid UTF-8"; return false; }
        i += n;
        std::string shown;
        Utf8(shown, cp);
        if (const char cell = TypingLanguageCell(cp)) { cells += cell; continue; }
        if (cp >= 32 && cp <= 126) {
            if (TypingLanguageReserved(char(cp))) { problem = "'" + shown + "' cannot be typed in this language"; return false; }
            cells += char(cp);
            continue;
        }
        problem = "'" + shown + "' is not available in this language";
        return false;
    }
    return true;
}

int DictionaryMeasure(std::string_view cells) {
    int sum = 0;
    for (const char c : cells) {
        const auto* letter = CellLetter(c);
        sum += Weight(letter && letter->base ? letter->base : c);
    }
    return sum;
}

std::string DictionaryQuizProblem(const std::vector<std::string>& answers) {
    const auto initial = [](std::string_view text) {
        const auto at = text.find_first_not_of(' ');
        if (at == std::string_view::npos) return std::string();
        size_t len = 1;
        while (at + len < text.size() && (static_cast<unsigned char>(text[at + len]) & 0xC0) == 0x80) ++len;
        std::string out(text.substr(at, len));
        if (out.size() == 1 && out[0] >= 'A' && out[0] <= 'Z') out[0] = char(out[0] - 'A' + 'a');
        return out;
    };
    std::set<std::string> correct, wrong;
    for (size_t i = 0; i < answers.size(); ++i)
        if (const std::string letter = initial(answers[i]); !letter.empty()) (i < kQuizCorrect ? correct : wrong).insert(letter);
    std::set<std::string> all = correct;
    all.insert(wrong.begin(), wrong.end());
    if (wrong.size() < 2) return "Wrong answers must start with at least two different letters, or this quiz cannot be set up.";
    if (all.size() < 3 || correct.empty()) return "This quiz needs answers with at least three different first letters.";
    return {};
}

bool DictionaryBankGrows(std::string_view bank) {
    return bank.rfind("Z000", 0) == 0 || FindTypingBuiltinBank(bank) != nullptr;
}

// ---- export / apply

Dictionary DictionaryExport(bool onlyEdited) {
    Dictionary d;
    d.language = ActiveCode();
    d.languageName = ActiveName();
    const auto names = onlyEdited ? TypingLanguageOverrideBankNames(TypingLanguageCode()) : AllBankNames();
    for (const auto& name : names) {
        const auto words = Current(name);
        if (words.empty()) continue;
        auto& list = d.banks[name];
        const auto added = TypingLanguageOverrideAdded(name);
        const bool fallback = DictionaryFallback(name), shipped = !fallback && DictionaryShipped(name);
        for (size_t i = 0; i < words.size(); ++i) {
            DictRecord r{words[i].measure, words[i].flags, {}, SymbolsOf(words[i].text), i < added.size() && added[i] ? 1 : -1};
            // an entry that still is the English text is written as that English text, not as the script's letters its cells would show
            // (Hindi "Alabama" is eight unrelated letters): a translator must be able to read the source. Inside an edited bank the entry says so.
            if (!shipped && (fallback || DictionaryEntryUntranslated(name, i))) {
                r.text = std::string(words[i].text);
                if (!fallback) r.english = 1;
            } else r.text = DictionaryCellsToText(words[i].text);
            list.push_back(std::move(r));
        }
        if (!onlyEdited && fallback) d.fallback.push_back(name);
    }
    return d;
}

bool DictionaryApply(const Dictionary& d, bool allowOtherLanguage, std::vector<std::string>& problems) {
    const std::string key = ActiveCode();
    bool ok = true;
    auto error = [&](std::string message) { AddProblem(problems, "error: " + std::move(message)); ok = false; };
    if (d.language != key && !allowOtherLanguage) error("the file is for language " + d.language + ", not " + key);
    struct Pending { std::string bank; std::vector<TypingOverrideRecord> records; };
    std::vector<Pending> pending;
    for (const auto& [name, records] : d.banks) {
        const auto current = Current(name);
        if (current.empty()) { AddProblem(problems, "warning: unknown bank " + name + " skipped"); continue; }
        const bool grows = DictionaryBankGrows(name);
        if (grows ? (records.empty() || records.size() > kDictionaryMaxPoolEntries) : records.size() != current.size()) {
            error("bank " + name + " has " + std::to_string(records.size()) + " entries, " +
                  (grows ? "allowed are 1.." + std::to_string(kDictionaryMaxPoolEntries) : "it must have " + std::to_string(current.size())));
            continue;
        }
        Pending p{name, {}};
        bool bankOk = true;
        // The file has no flags. The built-in lists KEYS / SHORT carry one tag value on every record (0x100 / 0x200, read by
        // nothing in the port), so a growing bank gives its new words the bank's own value; pools are all 0.
        uint16_t bankFlags = current.front().flags;
        for (const auto& c : current) if (c.flags != bankFlags) bankFlags = 0;
        // Origin: a bank that states it for any record is exact (unstated = shipped); older files state nothing, then the old rule
        // applies (the bank is larger than the shipped one and the text is not among the shipped words).
        bool stated = false, anyAdded = false;
        for (const auto& r : records) { if (r.added >= 0) stated = true; if (r.added == 1) anyAdded = true; }
        if (anyAdded && !grows) { error("bank " + name + ": \"added\" is only allowed in banks that can grow"); continue; }
        const auto shippedWords = Baseline(name);
        const bool fallbackListed = std::find(d.fallback.begin(), d.fallback.end(), name) != d.fallback.end();
        std::set<std::string> englishTexts;
        if (fallbackListed || std::any_of(records.begin(), records.end(), [](const DictRecord& x) { return x.english == 1; }))
            for (const auto& w : TypingEnglishWords(name)) englishTexts.insert(std::string(w.text));
        for (size_t i = 0; i < records.size(); ++i) {
            const auto& r = records[i];
            std::string cells, problem;
            const std::string where = name + " #" + std::to_string(i + 1);
            // The English source of an untranslated entry ("english": true, or any entry of a bank listed in "fallback") is taken as its own cells.
            if ((r.english == 1 || fallbackListed) && englishTexts.count(r.text)) cells = r.text;
            else if (!DictionaryTextToCells(r.text, cells, problem)) { error(Join({where, ": ", problem})); bankOk = false; continue; }
            if (cells.empty() || cells.size() > kDictionaryMaxTextCells) { error(where + ": text must have 1.." + std::to_string(kDictionaryMaxTextCells) + " characters"); bankOk = false; continue; }
            TypingOverrideRecord o;
            o.text = std::move(cells);
            if (stated) o.added = r.added == 1;
            else if (grows && records.size() > shippedWords.size()) {
                o.added = true;
                for (const auto& w : shippedWords) if (w.text == o.text) { o.added = false; break; }
            }
            o.measure = uint16_t(r.measure >= 0 ? r.measure : DictionaryMeasure(o.text));
            o.flags = uint16_t(r.flags >= 0 ? r.flags : (!grows && i < current.size() ? current[i].flags : bankFlags));
            if (!r.symbols.empty()) {
                if (!SymbolsToSpans(r.symbols, o.text.size(), o.spans, problem)) { error(Join({where, ": ", problem})); bankOk = false; continue; }
            } else if (DictionaryHasSymbols()) {   // no symbols in the file: the shipped ones of this reading
                const auto kept = TypingLanguageAksharas(o.text);
                o.spans.assign(kept.begin(), kept.end());
            }
            p.records.push_back(std::move(o));
        }
        if (!bankOk) continue;
        if (grows) for (auto& message : RepeatedEntries(name, p.records)) { error(std::move(message)); bankOk = false; }
        if (!bankOk) continue;
        if (ShapeOf(name) == Shape::Quiz) {
            std::vector<std::string> answers;
            for (size_t i = 1; i < records.size(); ++i) answers.push_back(records[i].text);
            if (const std::string warning = DictionaryQuizProblem(answers); !warning.empty()) AddProblem(problems, Join({"warning: ", name, ": ", warning}));
        }
        // word pools are picked by index ranges of the measure order: keep them sorted
        if (name.rfind("Z000", 0) == 0)
            std::stable_sort(p.records.begin(), p.records.end(), [](const auto& a, const auto& b) { return a.measure < b.measure; });
        pending.push_back(std::move(p));
    }
    if (problems.size() > 20) { problems.resize(20); AddProblem(problems, "... more problems not shown"); }
    if (!ok) return false;
    for (auto& p : pending) {
        if (Same(Baseline(p.bank), p.records)) TypingLanguageClearOverride(TypingLanguageCode(), p.bank);   // unchanged: no edit to keep
        else TypingLanguageSetOverride(TypingLanguageCode(), p.bank, p.records);
    }
    return true;
}

namespace {
std::vector<TypingOverrideRecord> CurrentCopy(std::string_view bank) {
    std::vector<TypingOverrideRecord> out;
    const auto added = TypingLanguageOverrideAdded(bank);
    size_t i = 0;
    for (const auto& w : Current(bank)) {
        TypingOverrideRecord r{w.measure, w.flags, std::string(w.text), {}, i < added.size() && added[i]};
        const auto spans = TypingLanguageAksharas(w.text);
        r.spans.assign(spans.begin(), spans.end());
        out.push_back(std::move(r));
        ++i;
    }
    return out;
}
}  // namespace

void DictionaryReset(std::string_view bank) { TypingLanguageClearOverride(TypingLanguageCode(), bank); }

void DictionaryResetAll() { TypingLanguageClearOverrides(TypingLanguageCode()); }

// ---- single edits

namespace {
// Installs a modified bank; a bank equal to the shipped words is no edit.
void Install(std::string_view bank, const std::vector<TypingOverrideRecord>& records) {
    if (Same(Baseline(bank), records)) DictionaryReset(bank);
    else TypingLanguageSetOverride(TypingLanguageCode(), bank, records);
}
// The index of another entry of a bank that grows with the same letters and symbols as entry `index`, or -1.
int RepeatOf(std::string_view bank, const std::vector<TypingOverrideRecord>& records, size_t index) {
    if (!DictionaryBankGrows(bank)) return -1;
    const std::string key = RecordKey(records[index].text, records[index].spans);
    for (size_t i = 0; i < records.size(); ++i) if (i != index && RecordKey(records[i].text, records[i].spans) == key) return int(i);
    return -1;
}
bool CheckText(std::string_view utf8, std::string& cells, std::string& problem) {
    if (!DictionaryTextToCells(utf8, cells, problem)) return false;
    if (cells.empty()) { problem = "the entry is empty"; return false; }
    if (cells.size() > kDictionaryMaxTextCells) { problem = "the entry is longer than " + std::to_string(kDictionaryMaxTextCells) + " characters"; return false; }
    return true;
}
int SortedIndex(std::vector<TypingOverrideRecord>& records, size_t at, std::string_view bank) {
    if (bank.rfind("Z000", 0) != 0) return int(at);
    TypingOverrideRecord moved = std::move(records[at]);
    records.erase(records.begin() + long(at));
    const auto place = std::upper_bound(records.begin(), records.end(), moved.measure, [](int m, const auto& r) { return m < r.measure; });
    const auto where = records.insert(place, std::move(moved));
    return int(where - records.begin());
}
}  // namespace

int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, std::string& problem) {
    return DictionaryEditEntry(bank, index, utf8, {}, problem);
}

int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem) {
    auto records = CurrentCopy(bank);
    if (index >= records.size()) { problem = "no such entry"; return -1; }
    std::string cells;
    if (!CheckText(utf8, cells, problem)) return -1;
    auto& r = records[index];
    const std::string oldKey = RecordKey(r.text, r.spans);
    const int offset = int(r.measure) - DictionaryMeasure(r.text);   // keeps the original's hand-tuned values
    r.measure = uint16_t(std::clamp(DictionaryMeasure(cells) + offset, 1, 65535));
    r.text = std::move(cells);
    r.spans.clear();
    if (!symbols.empty() && !SymbolsToSpans(symbols, r.text.size(), r.spans, problem)) return -1;
    if (symbols.empty()) { const auto kept = TypingLanguageAksharas(r.text); r.spans.assign(kept.begin(), kept.end()); }
    if (const int twin = RecordKey(r.text, r.spans) == oldKey ? -1 : RepeatOf(bank, records, index); twin >= 0) {
        problem = "this list already has \"" + Shown(r.text, r.spans) + "\" as entry " + std::to_string(twin + 1);
        return -1;
    }
    const int at = SortedIndex(records, index, bank);
    Install(bank, records);
    return at;
}

int DictionaryAddEntry(std::string_view bank, std::string_view utf8, std::string& problem) {
    return DictionaryAddEntry(bank, utf8, {}, problem);
}

int DictionaryAddEntry(std::string_view bank, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem) {
    if (!DictionaryBankGrows(bank)) { problem = "this group has a fixed number of entries"; return -1; }
    auto records = CurrentCopy(bank);
    if (records.size() >= kDictionaryMaxPoolEntries) { problem = "the list is full"; return -1; }
    std::string cells;
    if (!CheckText(utf8, cells, problem)) return -1;
    std::vector<TypingAkshara> spans;
    if (!symbols.empty() && !SymbolsToSpans(symbols, cells.size(), spans, problem)) return -1;
    records.push_back({uint16_t(DictionaryMeasure(cells)), 0, std::move(cells), std::move(spans), true});
    if (const int twin = RepeatOf(bank, records, records.size() - 1); twin >= 0) {
        problem = "this list already has \"" + Shown(records.back().text, records.back().spans) + "\" as entry " + std::to_string(twin + 1);
        return -1;
    }
    const int at = SortedIndex(records, records.size() - 1, bank);
    Install(bank, records);
    return at;
}

namespace {
// The entries of `bank` (copied) and the key of the entry that `utf8` + `symbols` would make; false if it is not a valid entry.
bool CandidateKey(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols,
                  std::vector<TypingOverrideRecord>& records, std::string& key, std::string& cells) {
    std::string problem;
    if (!DictionaryTextToCells(utf8, cells, problem) || cells.empty()) return false;
    std::vector<TypingAkshara> spans;
    if (!symbols.empty()) { if (!SymbolsToSpans(symbols, cells.size(), spans, problem)) return false; }
    else if (ignore >= 0) { const auto kept = TypingLanguageAksharas(cells); spans.assign(kept.begin(), kept.end()); }
    records = CurrentCopy(bank);
    key = RecordKey(cells, spans);
    return true;
}
}  // namespace

int DictionaryRepeatOf(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols) {
    if (!DictionaryBankGrows(bank)) return -1;
    std::vector<TypingOverrideRecord> records;
    std::string key, cells;
    if (!CandidateKey(bank, ignore, utf8, symbols, records, key, cells)) return -1;
    for (size_t i = 0; i < records.size(); ++i)
        if (int(i) != ignore && RecordKey(records[i].text, records[i].spans) == key) return int(i);
    return -1;
}

int DictionarySameReading(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols) {
    if (!DictionaryBankGrows(bank)) return -1;
    std::vector<TypingOverrideRecord> records;
    std::string key, cells;
    if (!CandidateKey(bank, ignore, utf8, symbols, records, key, cells)) return -1;
    const std::string letters = DictionaryCellsToText(cells);
    for (size_t i = 0; i < records.size(); ++i)
        if (int(i) != ignore && DictionaryCellsToText(records[i].text) == letters && RecordKey(records[i].text, records[i].spans) != key) return int(i);
    return -1;
}

bool DictionaryHasSymbols() {
    const auto* atlas = TypingLanguageAtlas();
    return atlas && atlas->referenceOnly && TypingLanguageHasSymbolMap();
}

bool DictionarySymbolAvailable(char32_t cp) { return GlyphOfSymbol(cp) >= 0; }

std::vector<DictSymbol> DictionarySplitSymbols(std::u32string_view symbols, std::string_view cells, bool& sure) {
    Splitter sp{symbols, cells, {}, {}, 0, false};
    sp.Run(0, 0);
    std::vector<DictSymbol> out;
    int at = 0;
    for (size_t i = 0; i < symbols.size(); ++i) {
        const int end = i < sp.best.size() ? sp.best[i] : int(cells.size());
        out.push_back({symbols[i], at, end});
        at = end;
    }
    sure = sp.solutions == 1 && !sp.anyUnknown;
    if (sp.solutions == 0) {   // nothing fits: spread evenly, the editor shows it as unsure
        sure = false;
        out.clear();
        at = 0;
        for (size_t i = 0; i < symbols.size(); ++i) {
            const int end = int(cells.size() * (i + 1) / symbols.size());
            out.push_back({symbols[i], at, std::max(end, at + 1)});
            at = out.back().end;
        }
    }
    return out;
}

bool DictionaryDeletable(std::string_view bank, size_t index) {
    const auto added = TypingLanguageOverrideAdded(bank);
    return index < added.size() && added[index];
}

bool DictionaryDeleteEntry(std::string_view bank, size_t index, std::string& problem) {
    if (!DictionaryDeletable(bank, index)) { problem = "only entries you added can be deleted"; return false; }
    auto records = CurrentCopy(bank);
    records.erase(records.begin() + long(index));
    Install(bank, records);
    return true;
}

bool DictionaryEntry(std::string_view bank, size_t index, DictRecord& out) {
    const auto words = Current(bank);
    if (index >= words.size()) return false;
    out = {words[index].measure, words[index].flags, DictionaryCellsToText(words[index].text), SymbolsOf(words[index].text)};
    return true;
}

size_t DictionaryBankSize(std::string_view bank) { return Current(bank).size(); }

bool DictionaryEdited(std::string_view bank) { return TypingLanguageHasOverride(TypingLanguageCode(), bank); }

// ---- translation state

bool DictionaryShipped(std::string_view bank) {
    if (TypingLanguageCode().empty()) return !TypingEnglishWords(bank).empty();   // built-in English: everything is the game's own text
    return !TypingLanguageShippedBank(bank).empty() && !TypingLanguageBankPlaceholder(bank);
}

bool DictionaryFallback(std::string_view bank) {
    return !DictionaryShipped(bank) && !DictionaryEdited(bank) && !TypingEnglishWords(bank).empty();
}

namespace {
struct BankState { uint32_t generation = 0; std::vector<bool> untranslated; };
// Only edited banks that the pack does not ship need a comparison; a cache keyed by the override generation keeps the editor's lists cheap.
const std::vector<bool>& UntranslatedOf(std::string_view bank) {
    static std::map<std::string, BankState, std::less<>> cache;
    static uint32_t cachedFor = 0;
    if (cachedFor != TypingLanguageGeneration()) { cache.clear(); cachedFor = TypingLanguageGeneration(); }
    auto& st = cache[std::string(bank)];
    if (st.generation == cachedFor) return st.untranslated;
    st.generation = cachedFor;
    st.untranslated.clear();
    const auto english = TypingEnglishWords(bank);
    std::set<std::string> letters;
    for (const auto& w : english) letters.insert(DictionaryCellsToText(w.text));
    const bool symbols = DictionaryHasSymbols();
    for (const auto& w : Current(bank)) {
        bool same = letters.count(DictionaryCellsToText(w.text)) != 0;
        if (same && symbols) {   // symbols the user gave (the pack has none for an English word) make it a translation
            const auto mine = TypingLanguageAksharas(w.text, TypingRecordKey(w.text)), shipped = TypingLanguageShippedAksharas(w.text);
            same = mine.size() == shipped.size() &&
                   std::equal(mine.begin(), mine.end(), shipped.begin(), [](const TypingAkshara& x, const TypingAkshara& y) { return x.glyph == y.glyph && x.start == y.start && x.end == y.end; });
        }
        st.untranslated.push_back(same);
    }
    return st.untranslated;
}
}  // namespace

bool DictionaryEntryUntranslated(std::string_view bank, size_t index) {
    if (DictionaryShipped(bank)) return false;
    if (!DictionaryEdited(bank)) return index < TypingEnglishWords(bank).size();
    const auto& flags = UntranslatedOf(bank);
    return index < flags.size() && flags[index];
}

std::string DictionaryEntryEnglish(std::string_view bank, size_t index) {
    if (!DictionaryEntryUntranslated(bank, index)) return {};
    const auto words = Current(bank);
    return index < words.size() ? std::string(words[index].text) : std::string();
}

DictProgress DictionaryBankProgress(std::string_view bank) {
    DictProgress p;
    const auto words = Current(bank);
    p.entries = int(words.size());
    if (DictionaryShipped(bank)) { p.translatedEntries = p.entries; return p; }
    if (DictionaryEdited(bank)) for (const bool same : UntranslatedOf(bank)) p.translatedEntries += same ? 0 : 1;
    p.translated = p.translatedEntries > 0;
    return p;
}

std::vector<std::string> DictionaryAllBanks() { return AllBankNames(); }

// ---- shared files

std::string DictionaryFileName() { return "todi18n-" + ActiveCode() + ".json"; }

bool DictionaryExportFile(const std::string& path, std::string& problem) {
    const std::string temp = path + ".tmp";
    std::error_code ec;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) { problem = "cannot write " + path; return false; }
        out << DictionaryToJson(DictionaryExport(false));
        out.flush();
        if (!out) { std::filesystem::remove(temp, ec); problem = "writing " + path + " failed"; return false; }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) { std::filesystem::remove(temp, ec); problem = "cannot write " + path; return false; }
    return true;
}

bool DictionaryImportFile(const std::string& path, std::vector<std::string>& problems, int* banks) {
    if (banks) *banks = 0;
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) { AddProblem(problems, "error: cannot read " + path); return false; }
    if (size > kDictionaryMaxFileBytes) { AddProblem(problems, "error: file is larger than 4 MB"); return false; }
    std::ifstream in(path, std::ios::binary);
    if (!in) { AddProblem(problems, "error: cannot read " + path); return false; }
    std::ostringstream text;
    text << in.rdbuf();
    Dictionary d;
    if (!DictionaryFromJson(text.str(), d, problems)) return false;
    if (!DictionaryApply(d, false, problems)) return false;
    if (banks) *banks = int(d.banks.size());
    if (!DictionarySaveUser()) { AddProblem(problems, "warning: the edits are active but could not be written to the save"); }
    return true;
}

// ---- the user's file

void DictionarySetUserPrefix(std::string prefix) { g_prefix = std::move(prefix); }

std::string DictionaryUserFile(std::string_view code) {
    if (g_prefix.empty()) return {};
    return g_prefix + ".typing.lang-" + (code.empty() ? std::string("en-GB") : std::string(code)) + ".json";
}

bool DictionarySaveUser() {
    const std::string path = DictionaryUserFile(TypingLanguageCode());
    const Dictionary d = DictionaryExport(true);
    if (path.empty()) return d.banks.empty();   // no save path: edits live in memory only, so report that they were not written
    std::error_code ec;
    if (d.banks.empty()) { std::filesystem::remove(path, ec); return true; }
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << DictionaryToJson(d);
        out.flush();
        if (!out) { std::filesystem::remove(temp, ec); return false; }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) { std::filesystem::remove(temp, ec); return false; }
    return true;
}

namespace {
std::string g_loadProblem, g_loadProblemCode;   // the last unusable user file and the language it belonged to
// A user file that cannot be used is moved aside (<file>.bad), so the next save cannot silently overwrite what the player wrote.
void Quarantine(std::string_view code, const std::string& path, const std::vector<std::string>& problems) {
    g_loadProblemCode = std::string(code);
    std::error_code ec;
    std::filesystem::remove(path + ".bad", ec);
    std::filesystem::rename(path, path + ".bad", ec);
    g_loadProblem = std::filesystem::path(path).filename().string() + (ec ? " could not be used" : " could not be used, kept as .bad");
    if (!problems.empty()) g_loadProblem += ": " + problems.front();
    std::fprintf(stderr, "todi18n: %s (%s)\n", g_loadProblem.c_str(), path.c_str());
}
}  // namespace

std::string DictionaryLoadProblem(std::string_view code) { return code == g_loadProblemCode ? g_loadProblem : std::string(); }

bool DictionaryLoadUser(std::string_view code) {
    const std::string path = DictionaryUserFile(code);
    if (path.empty()) return true;
    std::ifstream in(path, std::ios::binary);
    if (!in) return true;   // a problem reported by an earlier load of this language stays until another file is read
    if (g_loadProblemCode == code) { g_loadProblem.clear(); g_loadProblemCode.clear(); }
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    std::vector<std::string> problems;
    Dictionary d;
    TypingLanguageClearOverrides(code);
    if (!ec && size > kDictionaryMaxFileBytes) { in.close(); Quarantine(code, path, {"file is larger than 4 MB"}); return false; }
    std::ostringstream text;
    text << in.rdbuf();
    in.close();
    if (!DictionaryFromJson(text.str(), d, problems) || !DictionaryApply(d, false, problems)) { Quarantine(code, path, problems); return false; }
    return true;
}

void DictionaryInstallHook() {
    TypingLanguageSetHook([](std::string_view code) { DictionaryLoadUser(code); });
}

}  // namespace game
