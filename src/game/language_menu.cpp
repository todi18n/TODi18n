#include "game/language_menu.h"
#include <algorithm>
#include <cctype>
#include <map>
#include "game/typing_names.h"

namespace game {
namespace {
// English names for the sort and the label; the lang files' `menu` text is abbreviated for the old one-line selector.
const std::map<std::string_view, std::string_view>& Names() {
    static const std::map<std::string_view, std::string_view> names = {
        {"apc", "Levantine Arabic"}, {"ar", "Arabic"}, {"arz", "Egyptian Arabic"}, {"bn", "Bengali"}, {"de", "German"},
        {"en-GB", "English (UK)"}, {"en-US", "English (US)"}, {"es", "Spanish"}, {"es-MX", "Mexican Spanish"},
        {"fa", "Persian"}, {"fr", "French"}, {"ha", "Hausa"}, {"hi", "Hindi"}, {"it", "Italian"}, {"ja", "Japanese"},
        {"jv", "Javanese"}, {"ka", "Georgian"}, {"ko", "Korean"}, {"mr", "Marathi"}, {"pa", "Punjabi"}, {"pt", "Portuguese"},
        {"pt-BR", "Brazilian Portuguese"}, {"ro", "Romanian"}, {"ru", "Russian"}, {"ta", "Tamil"}, {"te", "Telugu"},
        {"tr", "Turkish"}, {"ur", "Urdu"}, {"vi", "Vietnamese"}, {"wuu", "Shanghainese"}, {"yo", "Yoruba"},
        {"yue", "Cantonese"}, {"zh", "Chinese"}};
    return names;
}
// Latin letters with accents (Latin-1, Latin Extended-A/B, Vietnamese, Yoruba) -> the plain letter. A letter that is not listed stays itself.
char32_t PlainLetter(char32_t c) {
    static const struct { const char32_t* from; char to; } groups[] = {
        {U"àáâãäåāăąǎạảấầẩẫậắằẳẵặ", 'a'}, {U"çćĉċč", 'c'}, {U"ďđ", 'd'}, {U"èéêëēĕėęěẹẻẽếềểễệ", 'e'}, {U"ĝğġģ", 'g'},
        {U"ĥħ", 'h'}, {U"ìíîïĩīĭįıǐịỉ", 'i'}, {U"ĵ", 'j'}, {U"ķ", 'k'}, {U"ĺļľŀł", 'l'}, {U"ñńņňŉ", 'n'},
        {U"òóôõöøōŏőǒọỏốồổỗộớờởỡợơ", 'o'}, {U"ŕŗř", 'r'}, {U"śŝşšșß", 's'}, {U"ţťŧț", 't'},
        {U"ùúûüũūŭůűųǔụủứừửữựư", 'u'}, {U"ŵ", 'w'}, {U"ýÿŷỳỵỷỹ", 'y'}, {U"źżž", 'z'}};
    for (const auto& g : groups)
        for (const char32_t* p = g.from; *p; ++p) if (*p == c) return char32_t(g.to);
    return c;
}
bool WordStart(const std::string& s, size_t at) { return at == 0 || s[at - 1] == ' ' || s[at - 1] == '(' || s[at - 1] == '-'; }
}  // namespace

std::string LanguageEnglishName(std::string_view code, std::string_view fallback) {
    const auto at = Names().find(code.empty() ? std::string_view("en-GB") : code);
    return at != Names().end() ? std::string(at->second) : std::string(fallback);
}

std::string LanguageFold(std::string_view utf8) {
    std::string out;
    for (size_t at = 0, n; at < utf8.size(); at += n) {
        char32_t cp;
        n = NameDecode(utf8, at, cp);
        if (!n) { n = 1; continue; }
        if (cp < 0x80) { out += char(std::tolower(static_cast<unsigned char>(cp))); continue; }
        // lower case of the Latin capitals above ASCII (Latin-1 / Extended-A pairs are 1 apart or 32 apart), then the plain letter
        char32_t lower = cp;
        if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) ) lower = cp + 32;
        else if (cp >= 0x100 && cp <= 0x17F && cp % 2 == 0 && !(cp >= 0x138 && cp <= 0x148) && cp != 0x130) lower = cp + 1;
        else if (cp >= 0x139 && cp <= 0x148 && cp % 2 == 1) lower = cp + 1;
        else if (cp >= 0x1EA0 && cp <= 0x1EF9 && cp % 2 == 0) lower = cp + 1;
        else if (cp == 0x218 || cp == 0x21A) lower = cp + 1;
        else if (cp >= 0x410 && cp <= 0x42F) lower = cp + 32;   // Cyrillic capitals
        else if (cp >= 0x400 && cp <= 0x40F) lower = cp + 80;
        NameAppend(out, PlainLetter(lower));
    }
    return out;
}

std::vector<LanguageEntry> LanguageEntries(const std::vector<TypingLanguageInfo>& installed) {
    const auto make = [](const std::string& code, const std::string& menu, const std::string& native) {
        LanguageEntry e;
        e.code = code == "en-GB" ? std::string() : code;
        e.english = LanguageEnglishName(code, menu);
        const bool english = code.rfind("en", 0) == 0 && (code.size() == 2 || code[2] == '-');
        e.native = english ? std::string() : native;
        e.label = e.native.empty() || e.native == e.english ? e.english : e.english + " (" + e.native + ")";
        e.folded = LanguageFold(e.label);
        return e;
    };
    std::vector<LanguageEntry> rest;
    for (const auto& info : installed) if (info.code != "en-GB") rest.push_back(make(info.code, info.menu, info.name));
    std::sort(rest.begin(), rest.end(), [](const LanguageEntry& a, const LanguageEntry& b) {
        const auto x = LanguageFold(a.english), y = LanguageFold(b.english);
        return x != y ? x < y : a.code < b.code;
    });
    std::vector<LanguageEntry> out;
    if (!TypingLanguageRestricted()) out.push_back(make("en-GB", "English (UK)", ""));   // a single-language build offers no English
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

std::vector<int> LanguageFilter(const std::vector<LanguageEntry>& entries, std::string_view filter) {
    std::string query = LanguageFold(filter);
    while (!query.empty() && query.back() == ' ') query.pop_back();
    while (!query.empty() && query.front() == ' ') query.erase(query.begin());
    std::vector<int> out;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& hay = entries[i].folded;
        bool hit = query.empty();
        for (size_t at = hay.find(query); !hit && at != std::string::npos; at = hay.find(query, at + 1))
            hit = WordStart(hay, at);
        if (hit) out.push_back(int(i));
    }
    return out;
}

}  // namespace game
