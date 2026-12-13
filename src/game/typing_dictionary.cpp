#include "game/typing_dictionary.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <random>
#include <sstream>
#include <utility>
#include "game/json_mini.h"
#include "game/string_join.h"
#include "game/typing_language.h"
#include "game/typing_keys.h"
#include "game/typing_names.h"
#include "game/typing_translations.h"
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


// The Vietnamese text that Telex symbols over `cells` spell: the symbols in order, a space where the cells between two have one.
std::u32string TelexText(const std::vector<DictSymbol>& symbols, std::string_view cells) {
    std::u32string text;
    int at = 0;
    for (const auto& sy : symbols) {
        if (!text.empty() && sy.start > at && sy.start <= int(cells.size()) && cells.substr(size_t(at), size_t(sy.start - at)).find(' ') != std::string_view::npos)
            text += U' ';
        text += sy.cp;
        at = sy.end;
    }
    return text;
}

// Checks "symbol:start:end" stretches against the text and the active language's glyphs; fills glyph spans. The symbols follow each
// other and cover the whole text, except in Telex, where they must be the canonical layout of the Vietnamese they spell
// (DictionaryTelex: the tone key that ends a syllable and the spaces belong to no symbol).
bool SymbolsToSpans(const std::vector<DictSymbol>& symbols, std::string_view cells, std::vector<TypingAkshara>& spans, std::string& problem) {
    spans.clear();
    const bool telex = TypingLanguageTelex();
    int at = 0;
    for (const auto& sy : symbols) {
        std::string shown;
        Utf8(shown, sy.cp);
        const int glyph = GlyphOfSymbol(sy.cp);
        if (glyph < 0) { problem = "the symbol '" + shown + "' is not available in this language"; return false; }
        if ((telex ? sy.start < at : sy.start != at) || sy.end <= sy.start || size_t(sy.end) > cells.size()) { problem = "the symbols do not follow each other over the text"; return false; }
        spans.push_back({glyph, sy.start, sy.end});
        at = sy.end;
    }
    if (telex) {
        const std::u32string text = TelexText(symbols, cells);
        std::string typed, why;
        std::vector<DictSymbol> want;
        if (!DictionaryTelex(text, typed, want, why)) { problem = why; return false; }
        const bool same = typed == cells && want.size() == symbols.size() &&
                          std::equal(want.begin(), want.end(), symbols.begin(), [](const DictSymbol& a, const DictSymbol& b) { return a.cp == b.cp && a.start == b.start && a.end == b.end; });
        if (!same) {
            std::string shown;
            for (const char32_t cp : text) Utf8(shown, cp);
            problem = "the symbols do not match the Telex: " + shown + " is typed " + typed;
            return false;
        }
        return true;
    }
    if (size_t(at) != cells.size()) { problem = "the symbols do not cover the whole text"; return false; }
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

}  // namespace

namespace {
constexpr size_t kQuizCorrect = 8;   // the first eight answers of a quiz are the correct ones
bool IsQuizBank(std::string_view bank) {
    const auto* b = FindTypingWordBank(bank);
    return b && b->group == 3;
}
}  // namespace

std::string DictionaryCellsToText(std::string_view cells) {
    std::string out;
    for (const char c : cells) {
        const auto* letter = CellLetter(c);
        if (letter) Utf8(out, letter->codepoint);
        else if (static_cast<unsigned char>(c) >= 0x80 && TypingLanguageOverlayAtlas()) out += char(c & 0x7F);   // the plain ASCII character (typing_language.cpp)
        else out += c;
    }
    return out;
}

// ---- Unicode normal form C (the files hold composed letters: ặ is one character, not a + breve + dot below)
namespace {
#include "game/typing_nfc_data.inc"
constexpr char32_t kHangulS = 0xAC00, kHangulL = 0x1100, kHangulV = 0x1161, kHangulT = 0x11A7;
constexpr int kHangulLCount = 19, kHangulVCount = 21, kHangulTCount = 28, kHangulN = kHangulVCount * kHangulTCount, kHangulSCount = kHangulLCount * kHangulN;

int CombiningClass(char32_t cp) {
    const auto* end = std::end(kNfcCombining);
    const auto* at = std::lower_bound(std::begin(kNfcCombining), end, cp, [](const auto& e, char32_t v) { return e.cp < v; });
    return at != end && at->cp == cp ? at->ccc : 0;
}

void Decompose(char32_t cp, std::u32string& out) {
    if (cp >= kHangulS && cp < kHangulS + kHangulSCount) {
        const int index = int(cp - kHangulS), t = index % kHangulTCount;
        out += char32_t(kHangulL + index / kHangulN);
        out += char32_t(kHangulV + (index % kHangulN) / kHangulTCount);
        if (t) out += char32_t(kHangulT + t);
        return;
    }
    const auto* end = std::end(kNfcDecomposition);
    const auto* at = std::lower_bound(std::begin(kNfcDecomposition), end, cp, [](const auto& e, char32_t v) { return e.cp < v; });
    if (at == end || at->cp != cp) { out += cp; return; }
    Decompose(at->first, out);
    if (at->second) Decompose(at->second, out);
}

char32_t Compose(char32_t a, char32_t b) {
    if (a >= kHangulL && a < kHangulL + kHangulLCount && b >= kHangulV && b < kHangulV + kHangulVCount)
        return kHangulS + char32_t((a - kHangulL) * kHangulN + (b - kHangulV) * kHangulTCount);
    if (a >= kHangulS && a < kHangulS + kHangulSCount && (a - kHangulS) % kHangulTCount == 0 && b > kHangulT && b < kHangulT + kHangulTCount)
        return a + (b - kHangulT);
    const auto* end = std::end(kNfcComposition);
    const auto* at = std::lower_bound(std::begin(kNfcComposition), end, std::pair{a, b}, [](const auto& e, const std::pair<char32_t, char32_t>& v) {
        return e.first != v.first ? e.first < v.first : e.second < v.second; });
    return at != end && at->first == a && at->second == b ? at->composed : 0;
}
}  // namespace

std::u32string DictionaryNfc(std::u32string_view text) {
    std::u32string full;
    for (const char32_t cp : text) Decompose(cp, full);
    for (size_t i = 1; i < full.size(); ++i) {   // canonical order: marks of a run by combining class, equal classes keep their order
        const int cc = CombiningClass(full[i]);
        if (!cc) continue;
        size_t j = i;
        while (j > 0 && CombiningClass(full[j - 1]) > cc) { std::swap(full[j], full[j - 1]); --j; }
    }
    std::u32string out;
    long starter = -1;
    for (const char32_t cp : full) {
        const int cc = CombiningClass(cp);
        if (starter >= 0) {
            const bool adjacent = size_t(starter) + 1 == out.size();
            if (adjacent || CombiningClass(out.back()) < cc)
                if (const char32_t joined = Compose(out[size_t(starter)], cp)) { out[size_t(starter)] = joined; continue; }
        }
        if (!cc) starter = long(out.size());
        out += cp;
    }
    return out;
}

bool DictionaryParseSymbol(std::string_view text, DictSymbol& out) {
    const size_t c1 = text.rfind(':');
    const size_t c0 = c1 == std::string_view::npos || c1 == 0 ? std::string_view::npos : text.rfind(':', c1 - 1);
    if (c0 == std::string_view::npos || c0 == 0 || !ValidUtf8(std::string(text.substr(0, c0)))) return false;
    std::u32string letter;   // the symbol in any normal form: one character once composed
    for (size_t at = 0; at < c0;) {
        char32_t cp = 0;
        const size_t n = NameDecode(text, at, cp);
        if (!n) return false;
        letter += cp;
        at += n;
    }
    letter = DictionaryNfc(letter);
    if (letter.size() != 1) return false;
    out.cp = letter[0];
    out.start = std::atoi(std::string(text.substr(c0 + 1)).c_str());
    out.end = std::atoi(std::string(text.substr(c1 + 1)).c_str());
    return true;
}

std::string DictionarySymbolString(const DictSymbol& symbol) {
    std::string one;
    Utf8(one, symbol.cp);
    return one + ":" + std::to_string(symbol.start) + ":" + std::to_string(symbol.end);
}

bool DictionarySpans(const std::vector<DictSymbol>& symbols, std::string_view cells, std::vector<TypingAkshara>& spans, std::string& problem) {
    return SymbolsToSpans(symbols, cells, spans, problem);
}

namespace {
bool LettersToCells(std::u32string_view text, std::string& cells, std::string& problem) {
    cells.clear();
    for (const char32_t cp : text) {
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
}  // namespace

bool DictionaryTextToCells(std::string_view utf8, std::string& cells, std::string& problem) {
    cells.clear();
    std::u32string decoded;
    for (size_t i = 0; i < utf8.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(utf8, i, cp);
        if (!n) { problem = "invalid UTF-8"; return false; }
        i += n;
        decoded += cp;
    }
    // The language's own letter table decides: text it can type as written is taken as written (Bengali and Tamil have a cell both for
    // a vowel sign and for its two parts, which NFC would join). Otherwise the text is normalized (NFC) and tried again, so a letter
    // written in pieces (a + breve + dot below) is the letter.
    if (LettersToCells(decoded, cells, problem)) return true;
    const std::u32string normal = DictionaryNfc(decoded);
    std::string again, ignored;
    if (normal != decoded && LettersToCells(normal, again, ignored)) { cells = std::move(again); return true; }
    return false;
}

int DictionaryMeasure(std::string_view cells) {
    int sum = 0;
    for (const char c : cells) {
        const auto* letter = CellLetter(c);
        sum += Weight(letter && letter->base ? letter->base : (static_cast<unsigned char>(c) >= 0x80 && TypingLanguageOverlayAtlas() ? char(c & 0x7F) : c));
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

// ---- keys and the user's translations (docs/DICTIONARY-KEYS.md)
// The user's edits are records by key (typing_translations.h), one set per language. The game reads banks through the overrides of
// typing_language.h, which are the resolved banks (ResolveBank) of every bank the user has records for.

namespace {
TypingKeys g_keys;
std::string g_keysDirectory;
std::map<std::string, UserTranslations> g_user;   // language code -> the user's records
uint32_t g_userVersion = 1;                       // bumped by every change of g_user (caches)

bool EnsureKeys(std::string& problem) {
    const std::string dir = TypingLanguageDirectory();
    if (dir != g_keysDirectory) { g_keys = TypingKeys{}; g_keysDirectory = dir; }
    if (!g_keys.LoadRegistry(dir, problem)) return false;
    const std::string code(TypingLanguageCode());
    return code.empty() || g_keys.LoadPack(dir, code, problem);
}

UserTranslations& User() {
    auto& u = g_user[ActiveCode()];
    u.language = ActiveCode();
    return u;
}

std::string BankOfKey(const UserTranslations& u, const std::string& key) {
    const auto name = TypingKeyParse(key);
    if (name.kind != TypingKeyKind::Local) return name.bank;
    for (const auto& k : u.keys) if (k.name == key) return k.bank;
    return {};
}
bool HasRecords(const UserTranslations& u, std::string_view bank) {
    return std::any_of(u.translations.begin(), u.translations.end(), [&](const KeyedTranslation& t) { return BankOfKey(u, t.key) == bank; });
}
void DropBank(UserTranslations& u, std::string_view bank) {
    u.translations.erase(std::remove_if(u.translations.begin(), u.translations.end(), [&](const KeyedTranslation& t) { return BankOfKey(u, t.key) == bank; }), u.translations.end());
    u.keys.erase(std::remove_if(u.keys.begin(), u.keys.end(), [&](const LocalKeyDefinition& k) { return k.bank == bank; }), u.keys.end());
}
void SetRecord(UserTranslations& u, KeyedTranslation t) {
    for (auto& r : u.translations) if (r.key == t.key) { r = std::move(t); return; }
    u.translations.push_back(std::move(t));
}
void EraseRecord(UserTranslations& u, const std::string& key) {
    u.translations.erase(std::remove_if(u.translations.begin(), u.translations.end(), [&](const KeyedTranslation& t) { return t.key == key; }), u.translations.end());
    u.keys.erase(std::remove_if(u.keys.begin(), u.keys.end(), [&](const LocalKeyDefinition& k) { return k.name == key; }), u.keys.end());
}
// The message ResolveBank gave about one key, without its prefix ("error: KEY: text; left out" -> "text").
std::string ProblemOf(const std::vector<std::string>& problems, const std::string& key) {
    for (const auto& m : problems) {
        const size_t at = m.find(key + ": ");
        if (at == std::string::npos) continue;
        std::string text = m.substr(at + key.size() + 2);
        if (const size_t end = text.rfind("; left out"); end != std::string::npos) text.resize(end);
        return text;
    }
    return {};
}
bool Failed(const std::vector<std::string>& problems) {
    return std::any_of(problems.begin(), problems.end(), [](const std::string& m) { return m.rfind("error:", 0) == 0; });
}

// The bank for the active language with the user's records; null while the keys cannot be read. Cached per change.
const ResolvedBank* ResolvedOf(std::string_view bank) {
    struct Entry { uint32_t generation = 0, version = 0; std::string code; bool ok = false; ResolvedBank resolved; };
    static std::map<std::string, Entry, std::less<>> cache;
    const std::string code = ActiveCode();
    auto at = cache.find(bank);
    if (at != cache.end() && at->second.generation == TypingLanguageGeneration() && at->second.version == g_userVersion && at->second.code == code)
        return at->second.ok ? &at->second.resolved : nullptr;
    if (at == cache.end()) at = cache.emplace(std::string(bank), Entry{}).first;
    Entry& e = at->second;
    e = {};
    e.generation = TypingLanguageGeneration();
    e.version = g_userVersion;
    e.code = code;
    std::string problem;
    std::vector<std::string> problems;
    e.ok = EnsureKeys(problem) && ResolveBank(bank, User(), g_keys, e.resolved, problems);
    return e.ok ? &e.resolved : nullptr;
}

// Makes the game play the bank as the user's records say; a bank without records is the shipped one.
void InstallBank(std::string_view bank) {
    ++g_userVersion;
    const std::string code(TypingLanguageCode());
    std::string problem;
    std::vector<std::string> problems;
    ResolvedBank r;
    if (!HasRecords(User(), bank) || !EnsureKeys(problem) || !ResolveBank(bank, User(), g_keys, r, problems)) { TypingLanguageClearOverride(code, bank); return; }
    TypingLanguageSetOverride(code, bank, r.records);
}

bool SameRecord(const TypingOverrideRecord& a, const TypingOverrideRecord& b) {
    return a.measure == b.measure && a.flags == b.flags && a.text == b.text && a.spans.size() == b.spans.size() &&
           std::equal(a.spans.begin(), a.spans.end(), b.spans.begin(), [](const TypingAkshara& x, const TypingAkshara& y) { return x.glyph == y.glyph && x.start == y.start && x.end == y.end; });
}
size_t IndexOfKey(const ResolvedBank& r, const std::string& key) {
    const auto at = std::find(r.keys.begin(), r.keys.end(), key);
    return at == r.keys.end() ? size_t(-1) : size_t(at - r.keys.begin());
}

// Validates the records of `file` against the active language, bank by bank, and installs them: `replaceAll` makes them the whole of the
// user's records (the user's file), otherwise they replace the records of the banks they name (an import). All or nothing.
bool ApplyTranslations(const UserTranslations& file, bool replaceAll, std::vector<std::string>& problems, int* bankCount) {
    std::string problem;
    if (!EnsureKeys(problem)) { AddProblem(problems, "error: " + problem); return false; }
    UserTranslations next = replaceAll ? UserTranslations{ActiveCode(), {}, {}} : User();
    next.language = ActiveCode();
    std::set<std::string> banks;
    for (const auto& t : file.translations) {
        const std::string bank = BankOfKey(file, t.key);
        if (bank.empty() || TypingEnglishWords(bank).empty()) AddProblem(problems, "warning: " + t.key + " is not in a bank of this game; skipped");
        else banks.insert(bank);
    }
    for (const auto& bank : banks) DropBank(next, bank);
    for (const auto& t : file.translations) if (banks.count(BankOfKey(file, t.key))) next.translations.push_back(t);
    for (const auto& k : file.keys) if (banks.count(k.bank)) next.keys.push_back(k);
    bool ok = true;
    for (const auto& bank : banks) {
        ResolvedBank r;
        std::vector<std::string> messages;
        if (!ResolveBank(bank, next, g_keys, r, messages)) ok = false;
        for (auto& m : messages) { if (m.rfind("error:", 0) == 0) ok = false; AddProblem(problems, m); }
        if (!ok) continue;
        if (DictionaryBankGrows(bank)) for (auto& message : RepeatedEntries(bank, r.records)) { AddProblem(problems, "error: " + message); ok = false; }
        if (IsQuizBank(bank) && r.records.size() > 1) {
            std::vector<std::string> answers;
            for (size_t i = 1; i < r.records.size(); ++i) answers.push_back(DictionaryCellsToText(r.records[i].text));
            if (const std::string warning = DictionaryQuizProblem(answers); !warning.empty()) AddProblem(problems, Join({"warning: ", bank, ": ", warning}));
        }
        std::set<std::string> alive(r.keys.begin(), r.keys.end());   // a record of a retired or unknown key is dropped
        next.translations.erase(std::remove_if(next.translations.begin(), next.translations.end(), [&](const KeyedTranslation& t) { return BankOfKey(next, t.key) == bank && !alive.count(t.key); }), next.translations.end());
        next.keys.erase(std::remove_if(next.keys.begin(), next.keys.end(), [&](const LocalKeyDefinition& k) { return !alive.count(k.name); }), next.keys.end());
    }
    if (!ok) return false;
    g_user[ActiveCode()] = std::move(next);
    for (const auto& bank : banks) InstallBank(bank);
    if (bankCount) *bankCount = int(banks.size());
    return true;
}
}  // namespace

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

void DictionaryReset(std::string_view bank) {
    DropBank(User(), bank);
    TypingLanguageClearOverride(TypingLanguageCode(), bank);
    ++g_userVersion;
}

void DictionaryResetAll() {
    g_user.erase(ActiveCode());
    TypingLanguageClearOverrides(TypingLanguageCode());
    ++g_userVersion;
}

std::string DictionaryPackSection(std::string_view bank) {
    const auto records = CurrentCopy(bank);
    std::string out = "bank " + std::string(bank) + " " + std::to_string(records.size()) + "\n";
    for (const auto& r : records) {
        out += std::to_string(r.measure) + " " + std::to_string(r.flags) + " " + r.text + "\n";
        if (const auto forms = TypingLanguageForms(r.text); !forms.empty()) {   // joined scripts: the glyph of every character, as the pack's own words have
            out += "&";
            for (const int glyph : forms) out += " " + std::to_string(glyph);
            out += "\n";
        }
        if (r.spans.empty()) continue;
        out += "@";
        for (const auto& a : r.spans) out += " " + std::to_string(a.glyph) + ":" + std::to_string(a.start) + (a.end >= 0 ? ":" + std::to_string(a.end) : "");
        out += "\n";
    }
    return out;
}

// ---- single edits

namespace {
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
KeyedTranslation RecordFor(const std::string& key, std::string_view utf8, const std::vector<DictSymbol>& symbols) {
    KeyedTranslation t;
    t.key = key;
    t.text = std::string(utf8);
    for (const auto& sy : symbols) t.symbols.push_back(DictionarySymbolString(sy));
    return t;
}
// A fresh local key: language code, a colon and four hex digits, not used by any key of the language.
std::string NewLocalKey(const UserTranslations& u) {
    static std::mt19937 random{std::random_device{}()};
    for (;;) {
        char suffix[8];
        std::snprintf(suffix, sizeof suffix, "%04x", unsigned(random() & 0xFFFF));
        const std::string name = ActiveCode() + ":" + suffix;
        if (std::none_of(u.keys.begin(), u.keys.end(), [&](const LocalKeyDefinition& k) { return k.name == name; })) return name;
    }
}
}  // namespace

int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, std::string& problem) {
    return DictionaryEditEntry(bank, index, utf8, {}, problem);
}

int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem) {
    if (!EnsureKeys(problem)) return -1;
    const ResolvedBank* now = ResolvedOf(bank);
    if (!now || index >= now->records.size()) { problem = "no such entry"; return -1; }
    std::string cells;
    if (!CheckText(utf8, cells, problem)) return -1;
    const std::string key = now->keys[index];
    const std::string oldKey = RecordKey(now->records[index].text, now->records[index].spans);
    UserTranslations next = User();
    SetRecord(next, RecordFor(key, utf8, symbols));
    ResolvedBank r;
    std::vector<std::string> problems;
    if (!ResolveBank(bank, next, g_keys, r, problems)) { problem = problems.empty() ? "the bank cannot be built" : problems.front(); return -1; }
    if (const std::string why = ProblemOf(problems, key); !why.empty()) { problem = why; return -1; }
    size_t at = IndexOfKey(r, key);
    if (at == size_t(-1)) { problem = "the entry could not be stored"; return -1; }
    if (RecordKey(r.records[at].text, r.records[at].spans) != oldKey)
        if (const int twin = RepeatOf(bank, r.records, at); twin >= 0) {
            problem = "this list already has \"" + Shown(r.records[at].text, r.records[at].spans) + "\" as entry " + std::to_string(twin + 1);
            return -1;
        }
    if (DictionaryShipped(bank) && !r.records[at].added) {   // a record that says what the pack says is no edit
        UserTranslations without = next;
        EraseRecord(without, key);
        ResolvedBank base;
        std::vector<std::string> ignored;
        if (ResolveBank(bank, without, g_keys, base, ignored)) {
            const size_t was = IndexOfKey(base, key);
            if (was != size_t(-1) && SameRecord(base.records[was], r.records[at])) { next = std::move(without); at = was; }
        }
    }
    g_user[ActiveCode()] = std::move(next);
    InstallBank(bank);
    return int(at);
}

int DictionaryAddEntry(std::string_view bank, std::string_view utf8, std::string& problem) {
    return DictionaryAddEntry(bank, utf8, {}, problem);
}

int DictionaryAddEntry(std::string_view bank, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem) {
    if (!DictionaryBankGrows(bank)) { problem = "this group has a fixed number of entries"; return -1; }
    if (!EnsureKeys(problem)) return -1;
    const ResolvedBank* now = ResolvedOf(bank);
    if (!now) { problem = "the bank cannot be built"; return -1; }
    if (now->records.size() >= kDictionaryMaxPoolEntries) { problem = "the list is full"; return -1; }
    std::string cells;
    if (!CheckText(utf8, cells, problem)) return -1;
    UserTranslations next = User();
    const std::string key = NewLocalKey(next);
    next.keys.push_back({key, std::string(bank)});
    SetRecord(next, RecordFor(key, utf8, symbols));
    ResolvedBank r;
    std::vector<std::string> problems;
    if (!ResolveBank(bank, next, g_keys, r, problems)) { problem = problems.empty() ? "the bank cannot be built" : problems.front(); return -1; }
    if (const std::string why = ProblemOf(problems, key); !why.empty()) { problem = why; return -1; }
    const size_t at = IndexOfKey(r, key);
    if (at == size_t(-1)) { problem = "the entry could not be stored"; return -1; }
    if (const int twin = RepeatOf(bank, r.records, at); twin >= 0) {
        problem = "this list already has \"" + Shown(r.records[at].text, r.records[at].spans) + "\" as entry " + std::to_string(twin + 1);
        return -1;
    }
    g_user[ActiveCode()] = std::move(next);
    InstallBank(bank);
    return int(at);
}

namespace {
// The entries of `bank` (copied) and the key of the entry that `utf8` + `symbols` would make; false if it is not a valid entry.
bool CandidateKey(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols,
                  std::vector<TypingOverrideRecord>& records, std::string& key, std::string& cells) {
    std::string problem;
    if (!DictionaryTextToCells(utf8, cells, problem) || cells.empty()) return false;
    std::vector<TypingAkshara> spans;
    if (!symbols.empty()) { if (!SymbolsToSpans(symbols, cells, spans, problem)) return false; }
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
    if (TypingLanguageTelex()) {   // one layout only: the Telex of the text (spaces are in it, they have no symbol)
        std::string typed, problem;
        std::vector<DictSymbol> out;
        sure = DictionaryTelex(symbols, typed, out, problem) && typed == cells;
        return sure ? out : std::vector<DictSymbol>{};
    }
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

// ---- Vietnamese (Telex), the same rules as todi18n's tools/todviet.py
namespace {
// The vowel letters by row (the letter and its Telex keys) and tone (none, sac, huyen, hoi, nga, nang).
constexpr const char32_t* kVietLower[] = {U"aáàảãạ", U"ăắằẳẵặ", U"âấầẩẫậ", U"eéèẻẽẹ", U"êếềểễệ", U"iíìỉĩị",
                                          U"oóòỏõọ", U"ôốồổỗộ", U"ơớờởỡợ", U"uúùủũụ", U"ưứừửữự", U"yýỳỷỹỵ"};
constexpr const char32_t* kVietUpper[] = {U"AÁÀẢÃẠ", U"ĂẮẰẲẴẶ", U"ÂẤẦẨẪẬ", U"EÉÈẺẼẸ", U"ÊẾỀỂỄỆ", U"IÍÌỈĨỊ",
                                          U"OÓÒỎÕỌ", U"ÔỐỒỔỖỘ", U"ƠỚỜỞỠỢ", U"UÚÙỦŨỤ", U"ƯỨỪỬỮỰ", U"YÝỲỶỸỴ"};
constexpr const char* kVietKeys[] = {"a", "aw", "aa", "e", "ee", "i", "o", "oo", "ow", "u", "uw", "y"};
constexpr char kToneKeys[] = "\0sfrxj";
constexpr int kVietRows = 12;
constexpr std::string_view kTelexPunct = ".,?!-'\"():;";

bool VietVowel(char32_t cp, int& row, int& tone, bool& upper) {
    for (int r = 0; r < kVietRows; ++r)
        for (int t = 0; t < 6; ++t) {
            if (kVietLower[r][t] == cp) { row = r; tone = t; upper = false; return true; }
            if (kVietUpper[r][t] == cp) { row = r; tone = t; upper = true; return true; }
        }
    return false;
}
char32_t VietAt(int row, int tone, bool upper) { return (upper ? kVietUpper : kVietLower)[row][tone]; }
}  // namespace

char32_t DictionaryComposeSymbol(char32_t letter, char32_t mark) {
    const std::u32string joined = DictionaryNfc(std::u32string{letter, mark});
    return joined.size() == 1 ? joined[0] : 0;
}

bool DictionaryTelex(std::u32string_view text, std::string& typed, std::vector<DictSymbol>& symbols, std::string& problem) {
    typed.clear();
    symbols.clear();
    while (!text.empty() && text.front() == U' ') text.remove_prefix(1);
    while (!text.empty() && text.back() == U' ') text.remove_suffix(1);
    if (text.empty()) { problem = "the text is empty"; return false; }
    char tone = 0;   // the tone key of the syllable being read: typed after its last letter
    auto shown = [](char32_t cp) { std::string s; Utf8(s, cp); return s; };
    for (size_t i = 0; i <= text.size(); ++i) {
        const char32_t cp = i < text.size() ? text[i] : 0;
        int row, t;
        bool upper;
        std::string keys;
        char key = 0;
        if (cp == U'đ' || cp == U'Đ') keys = cp == U'đ' ? "dd" : "DD";
        else if (VietVowel(cp, row, t, upper)) {
            keys = kVietKeys[row];
            if (upper) for (char& c : keys) c = char(c - 'a' + 'A');
            key = t ? char(upper ? kToneKeys[t] - 'a' + 'A' : kToneKeys[t]) : 0;
        } else if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z')) keys = std::string(1, char(cp));
        if (!keys.empty()) {   // a letter: its keys, the tone waits for the end of the syllable
            if (key) {
                if (tone) { problem = "two tones in one syllable"; return false; }
                tone = key;
            }
            symbols.push_back({cp, int(typed.size()), int(typed.size() + keys.size())});
            typed += keys;
            continue;
        }
        if (tone) typed += tone;   // anything else ends the syllable
        tone = 0;
        if (i == text.size()) break;
        if (cp == U' ') { typed += ' '; continue; }
        if (!(cp >= '0' && cp <= '9') && kTelexPunct.find(char(cp < 128 ? cp : 0)) == std::string_view::npos) {
            problem = "'" + shown(cp) + "' cannot be typed in Telex";
            return false;
        }
        symbols.push_back({cp, int(typed.size()), int(typed.size() + 1)});
        typed += char(cp);
    }
    if (typed.size() > kDictionaryMaxTextCells) { problem = "the text must have 1.." + std::to_string(kDictionaryMaxTextCells) + " characters"; return false; }
    return true;
}

bool DictionaryDeletable(std::string_view bank, size_t index) {
    const ResolvedBank* r = ResolvedOf(bank);
    return r && index < r->keys.size() && TypingKeyParse(r->keys[index]).kind == TypingKeyKind::Local;   // only the user's own words
}

bool DictionaryDeleteEntry(std::string_view bank, size_t index, std::string& problem) {
    if (!DictionaryDeletable(bank, index)) { problem = "only entries you added can be deleted"; return false; }
    const std::string key = ResolvedOf(bank)->keys[index];
    EraseRecord(User(), key);
    InstallBank(bank);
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

bool DictionaryEntryUntranslated(std::string_view bank, size_t index) {
    if (DictionaryShipped(bank)) return false;
    if (const ResolvedBank* r = ResolvedOf(bank)) return index < r->translated.size() && !r->translated[index];
    return !DictionaryEdited(bank) && index < TypingEnglishWords(bank).size();   // no keys to read: the English fallback of an unedited bank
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
    if (const ResolvedBank* r = ResolvedOf(bank); r && DictionaryEdited(bank)) for (const bool done : r->translated) p.translatedEntries += done ? 1 : 0;
    p.translated = p.translatedEntries > 0;
    return p;
}

std::vector<std::string> DictionaryAllBanks() { return AllBankNames(); }

std::string DictionaryEntryKey(std::string_view bank, size_t index) {
    const ResolvedBank* r = ResolvedOf(bank);
    return r && index < r->keys.size() ? r->keys[index] : std::string();
}

UserTranslations DictionaryUserTranslations() { return User(); }

bool DictionaryApplyTranslations(const UserTranslations& file, bool replaceAll, std::vector<std::string>& problems, int* banks) {
    if (banks) *banks = 0;
    if (file.language != ActiveCode()) { AddProblem(problems, "error: the file is for language " + file.language + ", not " + ActiveCode()); return false; }
    return ApplyTranslations(file, replaceAll, problems, banks);
}

// ---- shared files

std::string DictionaryFileName() { return "todi18n-" + ActiveCode() + ".json"; }

namespace {
// Writes `json` to `path` through a temporary file, so a failed write never leaves half a file.
bool WriteAtomic(const std::string& path, const std::string& json) {
    std::error_code ec;
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << json;
        out.flush();
        if (!out) { std::filesystem::remove(temp, ec); return false; }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) { std::filesystem::remove(temp, ec); return false; }
    return true;
}
}  // namespace

bool DictionaryExportFile(const std::string& path, std::string& problem) {
    if (!WriteAtomic(path, TranslationsToJson(User()))) { problem = "cannot write " + path; return false; }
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
    UserTranslations file;
    if (!TranslationsFromJson(text.str(), file, problems)) return false;
    if (file.language != ActiveCode()) { AddProblem(problems, "error: the file is for language " + file.language + ", not " + ActiveCode()); return false; }
    if (!ApplyTranslations(file, false, problems, banks)) return false;
    if (!DictionarySaveUser()) AddProblem(problems, "warning: the edits are active but could not be written to the save");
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
    const UserTranslations& u = User();
    if (path.empty()) return u.translations.empty();   // no save path: edits live in memory only, so report that they were not written
    std::error_code ec;
    if (u.translations.empty()) { std::filesystem::remove(path, ec); return true; }
    return WriteAtomic(path, TranslationsToJson(u));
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
    std::string keyProblem;
    if (!EnsureKeys(keyProblem)) {   // an install without the key files: the user's file is not at fault, so it stays where it is
        g_loadProblemCode = std::string(code);
        g_loadProblem = std::filesystem::path(path).filename().string() + " was not read: " + keyProblem;
        std::fprintf(stderr, "todi18n: %s\n", g_loadProblem.c_str());
        return false;
    }
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    std::vector<std::string> problems;
    TypingLanguageClearOverrides(code);
    g_user.erase(code.empty() ? std::string("en-GB") : std::string(code));
    ++g_userVersion;
    if (!ec && size > kDictionaryMaxFileBytes) { in.close(); Quarantine(code, path, {"file is larger than 4 MB"}); return false; }
    std::ostringstream text;
    text << in.rdbuf();
    in.close();
    UserTranslations file;
    if (!TranslationsFromJson(text.str(), file, problems) || file.language != ActiveCode() || !ApplyTranslations(file, true, problems, nullptr)) {
        if (file.language != ActiveCode() && problems.empty()) problems.push_back("the file is for another language");
        Quarantine(code, path, problems);
        return false;
    }
    return true;
}

void DictionaryInstallHook() {
    TypingLanguageSetHook([](std::string_view code) { DictionaryLoadUser(code); });
}

}  // namespace game
