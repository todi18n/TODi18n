#include "game/typing_language.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace game {
namespace {
struct DeadKey { char32_t accent, base, composed; };
#include "game/typing_dead_keys.inc"
struct Language {
    std::string code, menu, name;   // name: the language written in itself (lang file key `name`)
    std::string blob;  // the .bank file; record texts are views into it
    std::map<std::string, std::vector<TypingWordRecord>, std::less<>> banks;
    std::set<std::string, std::less<>> placeholders;   // banks of `banks` that only stand in for a translation
    std::vector<TypingLetter> letters;
    std::map<char32_t, char> cells;
    std::map<char, size_t> byCell;
    TypingGlyphAtlas atlas;
    bool hasAtlas = false;
    TypingGlyphAtlas overlay;  // Latin languages: the extra letters as todi18n's font cells (glyphcell), drawn over the model text
    bool hasOverlay = false;
    std::map<char, int> cellGlyphs;
    std::map<char, char32_t> keyCodepoints;  // Latin key -> the letter it types
    char32_t editorDelete = 'd', editorReset = 'r';   // Configuration Mode's hot keys (editor_delete / editor_reset: code point in hex, then the word they stand for)
    std::map<std::string_view, std::vector<TypingAkshara>> aksharas;   // by text: the FIRST record of that text (a fallback)
    std::map<const char*, std::pair<std::string_view, std::vector<TypingAkshara>>> aksharasAt;   // by record: text storage -> {text, glyphs}
    std::map<std::string_view, std::vector<int>> forms;
    bool telex = false;                   // `telex 1`: the typed line is Telex (Vietnamese), see DictionaryTelex
    std::map<char32_t, int> symbolGlyph;  // LANG.map: code point -> glyph of the atlas
    std::map<int, char32_t> glyphSymbol;
    // Run-time shaping of words the importer did not shape (user edits): font file, language tag, cluster rules (shape_* lines)
    std::string shapeFont, shapeTag, shapeStyle = "default";
    std::map<std::string, std::vector<std::pair<char32_t, char32_t>>> shapeClasses;
    std::map<std::string, std::vector<TypingAkshara>> shaped;   // word (cells) -> glyphs added at run time; empty = could not be shaped
    std::map<char32_t, std::pair<bool, bool>> rtlLetters;       // joined scripts: code point -> {joins the next letter, joins at all}
    std::map<std::array<int, 3>, int> rtlForms;                 // {code point, joined to the previous, joined to the next} -> glyph
    std::map<std::string, std::vector<int>> formed;             // word (cells) -> forms computed at run time
    std::map<std::u32string, int> shapedGlyphs;                 // cluster (+ bare flag) -> glyph id in the atlas
    int shelfX = -1, shelfY = 0;                                // where the next run-time glyph goes (-1: not yet computed)
};
TypingShapeFn g_shaper = nullptr;
struct OverrideBank {
    std::vector<std::string> texts;
    std::vector<TypingWordRecord> records;
    std::vector<bool> added;   // per record: added by the user
};
// language code -> text storage of an edited record -> {its text, glyph spans}: records of one text with different symbols (zh homophones)
// are told apart by their storage, which the callers keep (a TypingWordRecord's view, TypingPrompt::source).
std::map<std::string, std::map<const char*, std::pair<std::string, std::vector<TypingAkshara>>>> g_userSpansAt;
std::map<std::string, std::map<std::string, std::vector<TypingAkshara>, std::less<>>> g_userSpans;  // language code -> word text -> glyph spans of the user's edits
std::map<std::string, std::map<std::string, OverrideBank, std::less<>>, std::less<>> g_overrides;  // language code -> bank name -> edits
void (*g_hook)(std::string_view) = nullptr;
uint32_t g_generation = 1;   // bumped by every change of the overrides or the language
std::string OverrideKey(std::string_view code) { return code.empty() ? "en-GB" : std::string(code); }
Language g_lang;  // empty code = English
std::string g_directory = "lang";  // where the language files (and names.atlas) were last looked for

bool ReadFile(const std::filesystem::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream s; s << f.rdbuf(); out = s.str();
    return true;
}

bool Parse(Language& l, const std::string& code, const std::string& langText) {
    std::istringstream in(langText);
    std::string line;
    std::vector<std::pair<char32_t, char32_t>> aliases;
    std::vector<std::pair<char32_t, std::string>> spellings;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key; ls >> key;
        if (key == "name") { std::getline(ls >> std::ws, l.name); }
        else if (key == "glyphs") { ls >> l.atlas.baseline >> l.atlas.boxHeight >> l.atlas.fontSize >> l.atlas.pad; }
        else if (key == "overlay") { ls >> l.overlay.baseline >> l.overlay.boxHeight >> l.overlay.fontSize >> l.overlay.pad; }
        else if (key == "rtl") { l.atlas.rtl = true; }
        else if (key == "rtl_letter") { unsigned cp, dual, joinable; if (ls >> cp >> dual >> joinable) l.rtlLetters[cp] = {dual != 0, joinable != 0}; }
        else if (key == "form") { int cp, before, after, glyph; if (ls >> cp >> before >> after >> glyph) l.rtlForms[{cp, before, after}] = glyph; }
        else if (key == "shape_font") { ls >> l.shapeFont; }
        else if (key == "shape_lang") { ls >> l.shapeTag; }
        else if (key == "shape_style") { ls >> l.shapeStyle; }
        else if (key == "shape_class") {
            std::string name, range; ls >> name;
            while (ls >> range) {
                const size_t dash = range.find('-');
                const char32_t lo = char32_t(std::strtoul(range.c_str(), nullptr, 16));
                l.shapeClasses[name].push_back({lo, dash == std::string::npos ? lo : char32_t(std::strtoul(range.c_str() + dash + 1, nullptr, 16))});
            }
        }
        else if (key == "reference_only") { l.atlas.referenceOnly = true; }
        else if (key == "telex") { l.telex = true; }
        else if (key == "glyphcell") { unsigned cell; int glyph; if (ls >> cell >> glyph) l.cellGlyphs[char(cell)] = glyph; }
        else if (key == "editor_delete") { unsigned cp; if (ls >> std::hex >> cp && cp > 32) l.editorDelete = cp; }
        else if (key == "editor_reset") { unsigned cp; if (ls >> std::hex >> cp && cp > 32) l.editorReset = cp; }
        else if (key == "menu") { std::getline(ls >> std::ws, l.menu); }
        else if (key == "letter") {
            unsigned cp, cell, base, partner, upper; std::string how;
            if (!(ls >> cp >> cell >> base >> partner >> upper >> how) || cell < 33 || cell > 126) return false;
            TypingLetter t;
            t.codepoint = cp; t.cell = char(cell); t.base = char(base); t.partner = partner; t.upper = upper != 0;
            if (how.rfind("render:", 0) != 0) {
                std::istringstream ms(how); std::string mark;
                while (std::getline(ms, mark, ',')) t.marks.push_back(mark);
            }
            l.byCell[t.cell] = l.letters.size();
            l.cells[t.codepoint] = t.cell;
            l.letters.push_back(std::move(t));
        } else if (key == "ascii") {
            unsigned cp; std::string spelling;
            if (ls >> cp >> spelling) {
                for (char& c : spelling) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
                spellings.emplace_back(cp, spelling);
            }
        } else if (key == "key") {
            unsigned latin, target;
            if (ls >> latin >> target) l.keyCodepoints[char(latin)] = target;
        } else if (key == "alias") {
            unsigned a, b; if (ls >> a >> b) aliases.emplace_back(a, b);
        }
    }
    for (const auto& [cp, spelling] : spellings)
        if (const auto at = l.cells.find(cp); at != l.cells.end() && l.letters[l.byCell[at->second]].ascii.empty())
            l.letters[l.byCell[at->second]].ascii = spelling;
    for (auto [from, to] : aliases) if (const auto at = l.cells.find(to); at != l.cells.end()) l.cells[from] = at->second;
    l.code = code;
    return !l.menu.empty();
}

bool ParseBanks(Language& l) {
    size_t at = 0;
    std::vector<TypingWordRecord>* bank = nullptr;
    size_t expected = 0;
    while (at < l.blob.size()) {
        size_t end = l.blob.find('\n', at);
        if (end == std::string::npos) end = l.blob.size();
        const std::string_view line(l.blob.data() + at, end - at);
        at = end + 1;
        if (line.empty()) continue;
        if (line.rfind("@ ", 0) == 0) {  // the shaped glyphs of the record before: "glyph:start glyph:start ..."
            if (!bank || bank->empty()) return false;
            const std::string_view recordText = bank->back().text;
            std::vector<TypingAkshara> list;
            const std::string text(line.substr(2));
            std::istringstream in(text);
            std::string item;
            while (in >> item) {
                const size_t colon = item.find(':');
                if (colon == std::string::npos) return false;
                const size_t second = item.find(':', colon + 1);
                list.push_back({std::atoi(item.c_str()), std::atoi(item.c_str() + colon + 1),
                                second == std::string::npos ? -1 : std::atoi(item.c_str() + second + 1)});
            }
            l.aksharas.try_emplace(recordText, list);   // two records of one text (same reading, other symbols): the text alone finds the first
            l.aksharasAt[recordText.data()] = {recordText, std::move(list)};
            continue;
        }
        if (line.rfind("& ", 0) == 0) {  // one glyph per character of the record before (joined scripts)
            if (!bank || bank->empty()) return false;
            auto& list = l.forms[bank->back().text];
            list.clear();
            std::istringstream in{std::string(line.substr(2))};
            int glyph;
            while (in >> glyph) list.push_back(glyph);
            continue;
        }
        if (line.rfind("bank ", 0) == 0) {
            if (bank && bank->size() != expected) return false;
            const size_t space = line.find(' ', 5);
            if (space == std::string_view::npos) return false;
            const std::string name(line.substr(5, space - 5));
            expected = size_t(std::strtoul(std::string(line.substr(space + 1)).c_str(), nullptr, 10));
            if (line.find(" placeholder", space) != std::string_view::npos) l.placeholders.insert(name);   // words of the pool standing in for a translation
            bank = &l.banks[name];
            bank->reserve(expected);
            continue;
        }
        if (!bank) return false;
        char* p = nullptr;
        const std::string head(line.substr(0, std::min<size_t>(line.size(), 24)));
        const unsigned long measure = std::strtoul(head.c_str(), &p, 10);
        const unsigned long flags = std::strtoul(p, &p, 10);
        const size_t skip = size_t(p - head.c_str()) + 1;  // the space before the text
        if (skip > line.size()) return false;
        const auto text = line.substr(skip);
        bank->push_back({uint16_t(measure), uint16_t(flags), text, text});
    }
    return !bank || bank->size() == expected;
}
}  // namespace

namespace {
std::string g_only;   // single-language build (TypingLanguageRestrict): the only language that exists
}

void TypingLanguageRestrict(std::string_view code) { g_only = std::string(code); }
bool TypingLanguageRestricted() { return !g_only.empty(); }

std::vector<TypingLanguageInfo> TypingLanguagesInstalled(const std::string& directory) {
    // The menus ask every frame; parsing every lang/*.lang that often cost 15 ms a frame on a Raspberry Pi 3. The list only changes when
    // a file is added or removed, which moves the directory's modification time, so it is scanned again only then.
    static std::string cachedDirectory, cachedOnly;
    static std::filesystem::file_time_type cachedStamp;
    static std::vector<TypingLanguageInfo> cached;
    static bool valid = false;
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(directory, ec);
    if (!ec && valid && cachedDirectory == directory && cachedOnly == g_only && cachedStamp == stamp) return cached;
    std::vector<TypingLanguageInfo> found;
    for (const auto& e : std::filesystem::directory_iterator(directory, ec)) {
        if (e.path().extension() != ".lang") continue;
        if (!g_only.empty() && e.path().stem().string() != g_only) continue;
        auto bank = e.path(); bank.replace_extension(".bank");
        std::string text;
        if (!std::filesystem::exists(bank, ec) || !ReadFile(e.path(), text)) continue;
        Language probe;
        if (!Parse(probe, e.path().stem().string(), text)) continue;
        found.push_back({probe.code, probe.menu, probe.name});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.code < b.code; });
    cached = found; cachedDirectory = directory; cachedOnly = g_only; cachedStamp = stamp; valid = true;
    return found;
}

namespace {
bool LoadGlyphAtlas(TypingGlyphAtlas& atlas, const std::string& path) {
    std::string data;
    if (!ReadFile(path, data) || data.size() < 16 || data.compare(0, 4, "HGL2") != 0) return false;
    const auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, data.data() + at, 4); return v; };
    const uint32_t width = u32(4), height = u32(8), count = u32(12);
    if (!width || !height || width > 8192 || height > 8192) return false;
    const size_t table = 16, stream = table + size_t(count) * 8;
    if (data.size() < stream) return false;
    atlas.width = int(width); atlas.height = atlas.baseHeight = int(height); atlas.baseCount = int(count);
    atlas.rects.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint16_t r[4]; std::memcpy(r, data.data() + table + i * 8, 8);
        if (r[0] + r[2] > int(width) || r[1] + r[3] > int(height)) return false;
        atlas.rects[i] = {r[0], r[1], r[2], r[3]};
    }
    // zero runs and literals (tools/import_typing_language.py rle)
    const size_t total = size_t(width) * height;
    atlas.alpha.clear();
    atlas.alpha.reserve(total);
    for (size_t at = stream; at < data.size();) {
        const unsigned token = static_cast<unsigned char>(data[at++]);
        if (token >= 128) atlas.alpha.insert(atlas.alpha.end(), token - 127, 0);
        else {
            if (at + token + 1 > data.size()) return false;
            atlas.alpha.insert(atlas.alpha.end(), data.begin() + long(at), data.begin() + long(at + token + 1));
            at += token + 1;
        }
        if (atlas.alpha.size() > total) return false;
    }
    if (atlas.alpha.size() != total) return false;
    static uint32_t serial = 0;
    atlas.serial = ++serial;
    return true;
}
bool LoadAtlas(Language& l, const std::string& path) {
    if (!LoadGlyphAtlas(l.atlas, path)) return false;
    l.hasAtlas = true;
    return true;
}
}  // namespace

bool TypingLanguageSet(std::string_view code, const std::string& directory) {
    if (!g_only.empty()) code = g_only;   // single-language build: a saved setting or the English fallback means that language too
    g_directory = directory;
    if (code.empty() || code == "en") { g_lang = {}; ++g_generation; if (g_hook) g_hook(""); return true; }
    if (code == g_lang.code) return true;
    // Code names a file: refuse path separators.
    if (code.find_first_of("/\\.") != std::string_view::npos) return false;
    const std::filesystem::path base = std::filesystem::path(directory) / std::string(code);
    Language next;
    std::string langText;
    if (!ReadFile(base.string() + ".lang", langText) || !ReadFile(base.string() + ".bank", next.blob)) return false;
    if (!Parse(next, std::string(code), langText) || !ParseBanks(next)) return false;
    if (next.atlas.boxHeight > 0 && !LoadAtlas(next, base.string() + ".atlas")) return false;
    if (next.overlay.boxHeight > 0) {
        if (!LoadGlyphAtlas(next.overlay, base.string() + ".cells")) return false;
        next.hasOverlay = true;
    }
    if (next.hasAtlas) {  // LANG.map (optional): "glyphs ..." header, then "CODEPOINT GLYPH" lines
        std::string map;
        if (ReadFile(base.string() + ".map", map)) {
            std::istringstream in(map);
            std::string word;
            int a, b, c, d;
            unsigned long cp;
            int glyph;
            if (in >> word >> a >> b >> c >> d && word == "glyphs")
                while (in >> cp >> glyph)
                    if (glyph >= 0 && size_t(glyph) < next.atlas.rects.size()) {
                        next.symbolGlyph.emplace(char32_t(cp), glyph);
                        next.glyphSymbol.emplace(glyph, char32_t(cp));
                    }
        }
    }
    ++g_generation;
    g_lang = std::move(next);  // the moved blob keeps its buffer, so the views stay valid
    if (g_hook) g_hook(g_lang.code);
    return true;
}

void TypingLanguageLoadSetting(const std::string& settingsPath, const std::string& directory) {
    if (!g_only.empty()) { TypingLanguageSet(g_only, directory); return; }
    std::ifstream in(settingsPath);
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("language=", 0) == 0) { TypingLanguageSet(line.substr(9), directory); return; }
}

bool TypingIsDeadAccent(char32_t accent) {
    for (const auto& k : kDeadKeys) if (k.accent == accent) return true;
    return false;
}

char32_t TypingComposeDeadKey(char32_t accent, char32_t base) {
    for (const auto& k : kDeadKeys) if (k.accent == accent && k.base == base) return k.composed;
    return 0;
}

bool TypingLanguageActive() { return !g_lang.code.empty(); }

int TypingLanguageSymbolGlyph(char32_t cp) {
    const auto at = g_lang.symbolGlyph.find(cp);
    return at == g_lang.symbolGlyph.end() ? -1 : at->second;
}

bool TypingLanguageHasSymbolMap() { return !g_lang.symbolGlyph.empty(); }

bool TypingLanguageTelex() { return g_lang.telex; }

std::vector<char32_t> TypingLanguageSymbolList() {
    std::vector<char32_t> out;
    out.reserve(g_lang.symbolGlyph.size());
    for (const auto& [cp, glyph] : g_lang.symbolGlyph) if (cp > 32 && cp != 127) out.push_back(cp);   // std::map: already sorted
    return out;
}

char32_t TypingLanguageGlyphSymbol(int glyph) {
    const auto at = g_lang.glyphSymbol.find(glyph);
    return at == g_lang.glyphSymbol.end() ? 0 : at->second;
}

std::string_view TypingLanguageCode() { return g_lang.code; }

// Translated voice lines (docs/VOICE-TRANSLATION.md): LANG/voice/<path after "sound/voice/"> next to LANG.lang, e.g.
// "sound/voice/org/tod_l1r_1_001.wav" -> lang/de/voice/org/tod_l1r_1_001.wav.
static std::string g_voiceDirectory;  // GAME/voice (generated recordings); empty until the game folder is known
void TypingVoiceSetDirectory(const std::string& directory) { g_voiceDirectory = directory; }

std::string TypingVoiceOverride(std::string_view soundPath) {
    // The bank's paths are "sound/voice/org/x.wav"; the exe's voice table gives "Sound\\Voice\\ORG\\X.WAV" (some records with a
    // doubled backslash): fold both to the lower-case slash form the language folders use.
    std::string path;
    for (char c : soundPath) {
        if (c == '\\') c = '/';
        if (c == '/' && !path.empty() && path.back() == '/') continue;
        path += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    constexpr std::string_view kPrefix = "sound/voice/";
    if (g_lang.code.empty() || std::string_view(path).substr(0, kPrefix.size()) != kPrefix) return {};
    const std::string_view rel = std::string_view(path).substr(kPrefix.size());
    if (rel.find("..") != std::string_view::npos) return {};
    std::error_code ec;
    if (!g_voiceDirectory.empty()) {
        const std::filesystem::path own = std::filesystem::path(g_voiceDirectory) / g_lang.code / std::string(rel);
        if (std::filesystem::is_regular_file(own, ec)) return own.string();
    }
    const std::filesystem::path file = std::filesystem::path(g_directory) / g_lang.code / "voice" / std::string(rel);
    return std::filesystem::is_regular_file(file, ec) ? file.string() : std::string();
}

int TypingVoiceOverrideFrames(const std::string& file) {   // playing time of a RIFF WAV in 60 Hz frames, 0 if unreadable
    std::string bytes;
    if (!ReadFile(file, bytes) || bytes.size() <= 44 || bytes.compare(0, 4, "RIFF") != 0) return 0;
    uint32_t byteRate = 0, data = 0;
    for (size_t pos = 12; pos + 8 <= bytes.size();) {
        uint32_t len; memcpy(&len, &bytes[pos + 4], 4);
        if (bytes.compare(pos, 4, "fmt ") == 0 && pos + 20 <= bytes.size()) memcpy(&byteRate, &bytes[pos + 16], 4);
        if (bytes.compare(pos, 4, "data") == 0) { data = len; break; }
        pos += 8 + size_t(len) + (len & 1);
    }
    return byteRate ? int(double(data) * 60.0 / double(byteRate) + .5) : 0;
}

std::span<const TypingWordRecord> TypingLanguageBank(std::string_view name) {
    if (const auto lang = g_overrides.find(OverrideKey(g_lang.code)); lang != g_overrides.end())
        if (const auto at = lang->second.find(name); at != lang->second.end()) return at->second.records;
    return TypingLanguageShippedBank(name);
}

const std::string& TypingLanguageDirectory() { return g_directory; }

std::span<const TypingWordRecord> TypingLanguageShippedBank(std::string_view name) {
    if (g_lang.code.empty()) return {};
    const auto at = g_lang.banks.find(name);
    return at == g_lang.banks.end() ? std::span<const TypingWordRecord>{} : std::span<const TypingWordRecord>(at->second);
}

bool TypingLanguageBankPlaceholder(std::string_view name) {
    return !g_lang.code.empty() && g_lang.placeholders.count(name) != 0;
}

std::vector<std::string> TypingLanguageShippedBankNames() {
    std::vector<std::string> names;
    names.reserve(g_lang.banks.size());
    for (const auto& [name, _] : g_lang.banks) names.push_back(name);
    return names;
}

void TypingLanguageSetOverride(std::string_view code, std::string_view bank, const std::vector<TypingOverrideRecord>& records) {
    ++g_generation;
    OverrideBank next;
    next.texts.reserve(records.size());
    for (const auto& r : records) { next.texts.push_back(r.text); next.added.push_back(r.added); }
    next.records.reserve(records.size());
    for (size_t i = 0; i < records.size(); ++i) next.records.push_back({records[i].measure, records[i].flags, next.texts[i], next.texts[i]});
    auto& spans = g_userSpans[OverrideKey(code)];
    for (const auto& r : records) if (!r.spans.empty()) spans[r.text] = r.spans;
    auto& at = g_userSpansAt[OverrideKey(code)];
    auto& slot = g_overrides[OverrideKey(code)][std::string(bank)];
    for (const auto& old : slot.texts) at.erase(old.data());   // the replaced storage is about to go
    slot = std::move(next);   // moving the vectors keeps every string where it is
    for (size_t i = 0; i < records.size(); ++i) if (!records[i].spans.empty()) at[slot.texts[i].data()] = {slot.texts[i], records[i].spans};
}

void TypingLanguageClearOverride(std::string_view code, std::string_view bank) {
    const auto lang = g_overrides.find(OverrideKey(code));
    if (lang == g_overrides.end()) return;
    const auto slot = lang->second.find(bank);
    if (slot == lang->second.end()) return;
    auto& at = g_userSpansAt[OverrideKey(code)];
    for (const auto& old : slot->second.texts) at.erase(old.data());
    lang->second.erase(slot);
    ++g_generation;
    auto& spans = g_userSpans[OverrideKey(code)];   // the by-text map is rebuilt from what is left (a removed bank's symbols must not linger)
    spans.clear();
    for (const auto& entry : at) spans[entry.second.first] = entry.second.second;
    if (lang->second.empty()) g_overrides.erase(lang);
}

void TypingLanguageClearOverrides(std::string_view code) {
    ++g_generation;
    g_overrides.erase(OverrideKey(code));
    g_userSpans.erase(OverrideKey(code));
    g_userSpansAt.erase(OverrideKey(code));
}

std::vector<std::string> TypingLanguageOverrideBankNames(std::string_view code) {
    std::vector<std::string> names;
    if (const auto lang = g_overrides.find(OverrideKey(code)); lang != g_overrides.end())
        for (const auto& [name, _] : lang->second) names.push_back(name);
    return names;
}

bool TypingLanguageHasOverride(std::string_view code, std::string_view bank) {
    const auto lang = g_overrides.find(OverrideKey(code));
    return lang != g_overrides.end() && lang->second.find(bank) != lang->second.end();
}

std::vector<bool> TypingLanguageOverrideAdded(std::string_view bank) {
    if (const auto lang = g_overrides.find(OverrideKey(g_lang.code)); lang != g_overrides.end())
        if (const auto at = lang->second.find(bank); at != lang->second.end()) return at->second.added;
    return {};
}

void TypingLanguageSetHook(void (*hook)(std::string_view)) { g_hook = hook; }

const TypingLetter* TypingLanguageLetter(char cell) {
    if (g_lang.code.empty()) return nullptr;
    const auto at = g_lang.byCell.find(cell);
    return at == g_lang.byCell.end() ? nullptr : &g_lang.letters[at->second];
}

void TypingLanguageEditorKeys(char32_t& deleteKey, char32_t& resetKey) {
    deleteKey = g_lang.editorDelete;
    resetKey = g_lang.editorReset;
}

char TypingLanguageKeyCell(char latin) {
    const auto at = g_lang.keyCodepoints.find(latin);
    return at == g_lang.keyCodepoints.end() ? 0 : TypingLanguageCell(at->second);
}

char TypingLanguageCell(char32_t codepoint) {
    if (g_lang.code.empty()) return 0;
    const auto at = g_lang.cells.find(codepoint);
    if (at != g_lang.cells.end()) return at->second;
    // A Latin language takes the cells of some ASCII characters for its letters (French: the digits and $ @ / # % & * " ( ) :). Such a
    // character is still typable as the cell with bit 7 set, which the game draws as the plain ASCII character (world_typing_hud.cpp).
    if (g_lang.hasOverlay && codepoint >= 33 && codepoint <= 126 && TypingLanguageReserved(char(codepoint))) return char(codepoint | 0x80);
    return 0;
}

const TypingGlyphAtlas* TypingLanguageAtlas() { return g_lang.hasAtlas ? &g_lang.atlas : nullptr; }

const TypingGlyphAtlas* TypingLanguageOverlayAtlas() { return g_lang.hasOverlay ? &g_lang.overlay : nullptr; }

int TypingLanguageCellGlyph(char cell) {
    const auto at = g_lang.cellGlyphs.find(cell);
    return at == g_lang.cellGlyphs.end() ? -1 : at->second;
}

namespace {
// The glyph of every character of a word in the shape its neighbours give it (tools/import_typing_language.py's rule), for a word the
// importer has no entry for. -1: not a letter.
const std::vector<int>& FormWord(Language& l, std::string_view cells) {
    auto [at, fresh] = l.formed.try_emplace(std::string(cells));
    if (!fresh) return at->second;
    std::vector<char32_t> cps;
    for (const char c : cells) {
        char32_t cp = 0;
        if (const auto letter = l.byCell.find(c); letter != l.byCell.end()) cp = l.letters[letter->second].codepoint;
        else if (c >= 'a' && c <= 'z')   // the lower-case cell of a letter that joins the next one is the same letter
            if (const auto upper = l.byCell.find(char(c - 32)); upper != l.byCell.end()) cp = l.letters[upper->second].codepoint;
        cps.push_back(l.rtlLetters.count(cp) ? cp : 0);
    }
    const auto dual = [&](size_t i) { return i < cps.size() && cps[i] && l.rtlLetters[cps[i]].first; };
    const auto joinable = [&](size_t i) { return i < cps.size() && cps[i] && l.rtlLetters[cps[i]].second; };
    for (size_t i = 0; i < cps.size(); ++i) {
        int glyph = -1;
        if (cps[i]) {
            const bool before = i > 0 && dual(i - 1) && joinable(i), after = dual(i) && joinable(i + 1);
            if (const auto form = l.rtlForms.find({int(cps[i]), int(before), int(after)}); form != l.rtlForms.end()) glyph = form->second;
        }
        at->second.push_back(glyph);
    }
    return at->second;
}
}  // namespace

std::span<const int> TypingLanguageForms(std::string_view text) {
    if (g_lang.code.empty()) return {};
    if (const auto at = g_lang.forms.find(text); at != g_lang.forms.end()) return at->second;
    if (g_lang.rtlForms.empty()) return {};
    return FormWord(g_lang, text);
}


namespace {
bool InClass(const Language& l, const char* name, char32_t c) {
    const auto at = l.shapeClasses.find(name);
    if (at == l.shapeClasses.end()) return false;
    for (const auto& [lo, hi] : at->second) if (c >= lo && c <= hi) return true;
    return false;
}

// The code point a cell of a word stands for (letter cells; anything else is itself).
char32_t CellCodepoint(const Language& l, char cell) {
    const auto at = l.byCell.find(cell);
    return at == l.byCell.end() ? char32_t(static_cast<unsigned char>(cell)) : l.letters[at->second].codepoint;
}

// Splits a word into aksharas the way tools/todakshara.py's patterns do: {start, length} in cells.
std::vector<std::pair<size_t, size_t>> SplitAksharas(const Language& l, const std::u32string& t) {
    std::vector<std::pair<size_t, size_t>> out;
    const auto is = [&](size_t i, const char* name) { return i < t.size() && InClass(l, name, t[i]); };
    const auto run = [&](size_t i, const char* name) { while (is(i, name)) ++i; return i; };
    for (size_t i = 0; i < t.size();) {
        size_t j = i + 1;
        if (l.shapeStyle == "korean") {   // initial + vowel (+ second vowel) + final consonant(s) that no vowel follows
            if (is(i, "cons") && is(i + 1, "vowels")) {
                j = i + 2;
                if (is(j, "vowels")) ++j;
                if (is(j, "cons") && is(j + 1, "cons") && !is(j + 2, "vowels")) j += 2;
                else if (is(j, "cons") && !is(j + 1, "vowels")) ++j;
            }
        } else if (l.shapeStyle == "tamil") {
            if (is(i, "cons")) {
                if (is(i + 1, "virama")) j = i + 2;                       // consonant with the pulli
                else j = run(run(i + 1, "signs"), "marks");
            } else if (is(i, "vowels")) j = run(i + 1, "marks");
        } else if (l.shapeStyle == "javanese") {
            if (is(i, "cons")) {
                j = i + 1;
                while (true) {
                    if (is(j, "virama") && is(j + 1, "cons")) j += 2;     // pangkon + consonant (pasangan)
                    else if (is(j, "signs")) ++j;
                    else break;
                }
                j = run(j, "marks");
                if (is(j, "virama")) ++j;
            } else if (is(i, "vowels")) j = run(i + 1, "marks");
        } else if (is(i, "cons")) {
            j = i + 1;
            if (is(j, "nukta")) ++j;
            while (is(j, "virama") && is(j + 1, "cons")) { j += 2; if (is(j, "nukta")) ++j; }
            j = run(run(j, "signs"), "marks");
        } else if (is(i, "vowels")) j = run(i + 1, "marks");
        out.push_back({i, j - i});
        i = j;
    }
    return out;
}

bool Whitespace(char32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == 0xA0; }

// The syllable block of a cluster of compatibility jamo as the keyboard types them (compound vowels and final clusters as two
// keys), or the cluster itself (tools/todakshara.py hangul_show). Written with \u escapes: MSVC reads source in the system code page
// unless /utf-8 is given, which turned these literals into garbage and broke Korean on Windows.
std::u32string HangulShow(const std::u32string& cluster) {
    static const char32_t* const kInitial = U"\u3131\u3132\u3134\u3137\u3138\u3139\u3141\u3142\u3143\u3145\u3146\u3147\u3148\u3149\u314a\u314b\u314c\u314d\u314e";
    static const std::u32string kVowel[21] = {U"\u314f", U"\u3150", U"\u3151", U"\u3152", U"\u3153", U"\u3154", U"\u3155", U"\u3156", U"\u3157", U"\u3157\u314f", U"\u3157\u3150", U"\u3157\u3163", U"\u315b", U"\u315c", U"\u315c\u3153",
                                              U"\u315c\u3154", U"\u315c\u3163", U"\u3160", U"\u3161", U"\u3161\u3163", U"\u3163"};
    static const std::u32string kFinal[28] = {U"", U"\u3131", U"\u3132", U"\u3131\u3145", U"\u3134", U"\u3134\u3148", U"\u3134\u314e", U"\u3137", U"\u3139", U"\u3139\u3131", U"\u3139\u3141", U"\u3139\u3142", U"\u3139\u3145",
                                              U"\u3139\u314c", U"\u3139\u314d", U"\u3139\u314e", U"\u3141", U"\u3142", U"\u3142\u3145", U"\u3145", U"\u3146", U"\u3147", U"\u3148", U"\u314a", U"\u314b", U"\u314c", U"\u314d", U"\u314e"};
    if (cluster.size() < 2) return cluster;
    const auto initial = std::u32string(kInitial).find(cluster[0]);
    if (initial == std::u32string::npos) return cluster;
    for (int v = 0; v < 21; ++v) {
        if (cluster.compare(1, kVowel[v].size(), kVowel[v]) != 0) continue;
        const std::u32string rest = cluster.substr(1 + kVowel[v].size());
        for (int t = 0; t < 28; ++t)
            if (rest == kFinal[t]) return std::u32string(1, char32_t(0xAC00 + (int(initial) * 21 + v) * 28 + t));
    }
    return cluster;
}

// Adds a rendered strip to the atlas on the next free shelf position; -1 if the atlas is full.
int AppendGlyph(Language& l, const TypingShapeResult& strip) {
    TypingGlyphAtlas& a = l.atlas;
    if (strip.width <= 0 || strip.width > a.width) return -1;
    if (l.shelfX < 0) {
        l.shelfX = 0; l.shelfY = 0;
        for (const auto& r : a.rects) {
            if (r.y > l.shelfY) { l.shelfY = r.y; l.shelfX = 0; }
            if (r.y == l.shelfY) l.shelfX = std::max(l.shelfX, int(r.x) + int(r.w));
        }
    }
    if (l.shelfX + strip.width > a.width) { l.shelfX = 0; l.shelfY += a.boxHeight; }
    if (l.shelfY + a.boxHeight > 8192) return -1;
    if (l.shelfY + a.boxHeight > a.height) { a.height = l.shelfY + a.boxHeight; a.alpha.resize(size_t(a.width) * size_t(a.height), 0); }
    for (int y = 0; y < a.boxHeight; ++y)
        std::memcpy(a.alpha.data() + size_t(l.shelfY + y) * size_t(a.width) + size_t(l.shelfX), strip.alpha.data() + size_t(y) * size_t(strip.width), size_t(strip.width));
    a.rects.push_back({uint16_t(l.shelfX), uint16_t(l.shelfY), uint16_t(strip.width), uint16_t(a.boxHeight)});
    l.shelfX += strip.width;
    return int(a.rects.size()) - 1;
}

// Shapes a word that has no importer-made entry; empty if the language has no shaper or a cluster fails.
const std::vector<TypingAkshara>& ShapeWord(Language& l, std::string_view cells) {
    static const std::vector<TypingAkshara> none;
    const auto known = l.shaped.find(std::string(cells));
    if (known != l.shaped.end()) return known->second;
    auto& result = l.shaped[std::string(cells)];
    if (!g_shaper || l.shapeFont.empty() || !l.hasAtlas || l.atlas.referenceOnly || l.atlas.rtl) return none;
    std::u32string text;
    for (const char c : cells) text.push_back(CellCodepoint(l, c));
    for (const auto& [start, length] : SplitAksharas(l, text)) {
        std::u32string piece = text.substr(start, length);
        if (length == 1 && Whitespace(piece[0])) continue;
        if (l.shapeStyle == "korean") piece = HangulShow(piece);
        // a mark or sign on its own is drawn unshaped (the shaper would add a dotted circle)
        const bool bare = l.shapeStyle != "korean" && length == 1 && !InClass(l, "cons", piece[0]) && !InClass(l, "vowels", piece[0]);
        const std::u32string key = piece + (bare ? U"\x1" : U"");
        int glyph;
        if (const auto at = l.shapedGlyphs.find(key); at != l.shapedGlyphs.end()) glyph = at->second;
        else {
            TypingShapeJob job;
            job.fontPath = (std::filesystem::path(g_directory) / l.shapeFont).string();
            job.languageTag = l.shapeTag; job.text = bare ? piece + U"\x1" : piece;   // a trailing U+0001 marks "bare" for the shaper
            job.size = l.atlas.fontSize; job.baseline = l.atlas.baseline; job.height = l.atlas.boxHeight; job.pad = l.atlas.pad;
            TypingShapeResult strip;
            glyph = g_shaper(job, strip) ? AppendGlyph(l, strip) : -1;
            l.shapedGlyphs[key] = glyph;
        }
        if (glyph < 0) { result.clear(); return none; }
        result.push_back({glyph, int(start), -1});
    }
    return result;
}
}  // namespace

void TypingLanguageSetShaper(TypingShapeFn shaper) { g_shaper = shaper; }

uint32_t TypingLanguageGeneration() { return g_generation; }

std::span<const TypingAkshara> TypingLanguageShippedAksharas(std::string_view text) {
    if (g_lang.code.empty()) return {};
    if (const auto at = g_lang.aksharas.find(text); at != g_lang.aksharas.end()) return at->second;
    return {};
}

std::span<const TypingAkshara> TypingLanguageAksharas(std::string_view text) { return TypingLanguageAksharas(text, TypingRecordKey(text)); }

std::span<const TypingAkshara> TypingLanguageAksharas(std::string_view text, const char* record) {
    if (record) {   // this very record (the pointer is only compared, never read; the stored text guards against a reused address)
        if (const auto lang = g_userSpansAt.find(OverrideKey(g_lang.code)); lang != g_userSpansAt.end())
            if (const auto at = lang->second.find(record); at != lang->second.end() && at->second.first == text) return at->second.second;
        if (const auto at = g_lang.aksharasAt.find(record); at != g_lang.aksharasAt.end() && at->second.first == text) return at->second.second;
    }
    if (const auto lang = g_userSpans.find(OverrideKey(g_lang.code)); lang != g_userSpans.end())
        if (const auto at = lang->second.find(text); at != lang->second.end()) return at->second;
    if (g_lang.code.empty()) return {};
    if (const auto at = g_lang.aksharas.find(text); at != g_lang.aksharas.end()) return at->second;
    if (g_lang.shapeFont.empty()) return {};
    return ShapeWord(g_lang, text);
}

std::string_view TypingLanguageAscii(char cell) {
    const auto* t = TypingLanguageLetter(cell);
    return t ? std::string_view(t->ascii) : std::string_view();
}

bool TypingLanguageReserved(char c) {
    if (TypingLanguageLetter(c)) return true;
    // a letter cell is the same key in the other case (Hindi's क is the cell A: a typed a must not match it)
    const char other = c >= 'a' && c <= 'z' ? char(c - 32) : c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return other != c && TypingLanguageLetter(other) != nullptr;
}

char TypingLanguageFold(char c) {
    if (c >= 'A' && c <= 'Z') return char(c + ('a' - 'A'));
    if (const auto* t = TypingLanguageLetter(c); t && t->upper && t->partner) {
        if (const char cell = TypingLanguageCell(t->partner)) return cell;
        if (t->partner < 127) return TypingLanguageFold(char(t->partner));  // I with a dot folds to the plain i
    }
    return c;
}

namespace {
struct NameGlyphs {
    bool tried = false;
    TypingGlyphAtlas atlas;
    std::map<char32_t, int> glyphs;
};
NameGlyphs g_names;
struct UiGlyphs {
    bool tried = false;
    TypingGlyphAtlas atlas;
    std::map<char32_t, int> regular, bold, serif, italic;
};
UiGlyphs g_ui;
void LoadUiGlyphs() {
    if (g_ui.tried) return;
    g_ui.tried = true;
    const std::filesystem::path base = std::filesystem::path(g_directory) / "ui";
    std::string map;
    TypingGlyphAtlas atlas;
    if (!ReadFile(base.string() + ".map", map) || !LoadGlyphAtlas(atlas, base.string() + ".atlas")) return;
    std::istringstream in(map);
    std::string word;
    if (!(in >> word >> atlas.baseline >> atlas.boxHeight >> atlas.fontSize >> atlas.pad) || word != "glyphs") return;
    std::string style;
    unsigned long cp;
    int glyph;
    while (in >> style >> cp >> glyph)
        if (glyph >= 0 && size_t(glyph) < atlas.rects.size()) (style == "b" ? g_ui.bold : style == "s" ? g_ui.serif : style == "i" ? g_ui.italic : g_ui.regular)[char32_t(cp)] = glyph;
    g_ui.atlas = std::move(atlas);
}
void LoadNameGlyphs() {
    if (g_names.tried) return;
    g_names.tried = true;
    const std::filesystem::path base = std::filesystem::path(g_directory) / "names";
    std::string map;
    TypingGlyphAtlas atlas;
    if (!ReadFile(base.string() + ".map", map) || !LoadGlyphAtlas(atlas, base.string() + ".atlas")) return;
    std::istringstream in(map);
    std::string word;
    if (!(in >> word >> atlas.baseline >> atlas.boxHeight >> atlas.fontSize >> atlas.pad) || word != "glyphs") return;
    unsigned long cp;
    int glyph;
    while (in >> cp >> glyph)
        if (glyph >= 0 && size_t(glyph) < atlas.rects.size()) g_names.glyphs[char32_t(cp)] = glyph;
    g_names.atlas = std::move(atlas);
}
}  // namespace

const TypingGlyphAtlas* TypingNameAtlas() {
    LoadNameGlyphs();
    return g_names.glyphs.empty() ? nullptr : &g_names.atlas;
}

int TypingNameGlyph(char32_t codepoint) {
    LoadNameGlyphs();
    const auto at = g_names.glyphs.find(codepoint);
    return at == g_names.glyphs.end() ? -1 : at->second;
}

void TypingNameReload() { g_names = {}; g_ui = {}; }

const TypingGlyphAtlas* TypingUiAtlas() {
    LoadUiGlyphs();
    return g_ui.regular.empty() ? nullptr : &g_ui.atlas;
}

int TypingUiSerifGlyph(char32_t codepoint) {
    LoadUiGlyphs();
    const auto at = g_ui.serif.find(codepoint);
    return at == g_ui.serif.end() ? -1 : at->second;
}

int TypingUiItalicGlyph(char32_t codepoint) {
    LoadUiGlyphs();
    const auto at = g_ui.italic.find(codepoint);
    return at == g_ui.italic.end() ? -1 : at->second;
}

int TypingUiGlyph(char32_t codepoint, bool bold) {
    LoadUiGlyphs();
    const auto& table = bold ? g_ui.bold : g_ui.regular;
    const auto at = table.find(codepoint);
    return at == table.end() ? -1 : at->second;
}

} // namespace game
