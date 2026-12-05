#include "game/key_layout.h"
#include <cstdio>
#include <cstdlib>
#include <set>

namespace {
void Require(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
}  // namespace

int main() {
    using game::KeyLayout;
    using game::KeyLabelFor;
    // US art: every printable character is its own label (letters upper case).
    for (unsigned c = 0x21; c < 0x7F; ++c) {
        const uint32_t expect = c >= 'a' && c <= 'z' ? c - 32 : c;
        Require(KeyLabelFor(KeyLayout::US, (unsigned char)c) == expect, "US label");
        Require(!game::KeyLabelDiffers(KeyLayout::US, (unsigned char)c), "US never differs");
    }
    // German: Y and Z swap, umlauts sit where [ ; ' are.
    Require(KeyLabelFor(KeyLayout::DE, 'y') == 'Z' && KeyLabelFor(KeyLayout::DE, 'Z') == 'Y', "Y / Z");
    Require(KeyLabelFor(KeyLayout::DE, '[') == 0xFC && KeyLabelFor(KeyLayout::DE, '{') == 0xDC && KeyLabelFor(KeyLayout::DE, ';') == 0xF6 && KeyLabelFor(KeyLayout::DE, '"') == 0xC4, "umlauts");
    // The characters of a German keyboard without AltGr (the user's list) are all reachable as the label of a key position, so the
    // special-key lessons can ask for every one of them.
    const char32_t wanted[] = U"+*'#äüö_-.:,;?ß=)(/&%$§\"!";
    std::set<uint32_t> reachable;
    for (unsigned c = 0x21; c < 0x7F; ++c) reachable.insert(KeyLabelFor(KeyLayout::DE, (unsigned char)c));
    for (const char32_t* w = wanted; *w; ++w) {
        uint32_t label = *w;
        if (!reachable.count(label)) { std::fprintf(stderr, "unreachable German character U+%04X\n", (unsigned)*w); return 1; }
    }
    // French (AZERTY): A / Q, Z / W swap, M sits on the ; position, digits need Shift.
    Require(KeyLabelFor(KeyLayout::FR, 'q') == 'A' && KeyLabelFor(KeyLayout::FR, 'A') == 'Q' && KeyLabelFor(KeyLayout::FR, 'w') == 'Z' && KeyLabelFor(KeyLayout::FR, 'Z') == 'W', "AZERTY letters");
    Require(KeyLabelFor(KeyLayout::FR, ';') == 'M' && KeyLabelFor(KeyLayout::FR, 'M') == ',', "M position");
    Require(KeyLabelFor(KeyLayout::FR, '2') == 0xE9 && KeyLabelFor(KeyLayout::FR, '@') == '2', "digit row");
    // The characters of a French keyboard without AltGr are all labels of some position (except ?, the shifted M key: a lesson that asks for a US letter never asks for its shifted label).
    const char32_t frWanted[] = U"&é\"'(-è_çà)=^$ù*!:;,²£µ§%./°¨+<>";
    std::set<uint32_t> frReachable;
    for (unsigned c = 0x21; c < 0x7F; ++c) frReachable.insert(KeyLabelFor(KeyLayout::FR, (unsigned char)c));
    for (const char32_t* w = frWanted; *w; ++w)
        if (*w != U'<' && *w != U'>' && !frReachable.count(*w)) { std::fprintf(stderr, "unreachable French character U+%04X\n", (unsigned)*w); return 1; }
    for (char d = '0'; d <= '9'; ++d) if (!frReachable.count(d)) { std::fprintf(stderr, "unreachable French digit %c\n", d); return 1; }
    Require(game::KeyLayoutForLanguage("fr") == KeyLayout::FR && game::KeyLayoutForLanguage("de") == KeyLayout::DE && game::KeyLayoutForLanguage("") == KeyLayout::US, "language to layout");
    // Italian: letters stay, è ò à ù ì sit on [ ; \' \\ =, shifted é ç ° §.
    Require(KeyLabelFor(KeyLayout::IT, 'q') == 'Q' && KeyLabelFor(KeyLayout::IT, '[') == 0xE8 && KeyLabelFor(KeyLayout::IT, '{') == 0xE9, "IT è é");
    Require(KeyLabelFor(KeyLayout::IT, ';') == 0xF2 && KeyLabelFor(KeyLayout::IT, '\'') == 0xE0 && KeyLabelFor(KeyLayout::IT, '\\') == 0xF9 && KeyLabelFor(KeyLayout::IT, '=') == 0xEC, "IT ò à ù ì");
    const char32_t itWanted[] = U"\\'ìè+ùòà,.-!\"£$%&/()=?^|é*§ç°;:_";
    std::set<uint32_t> itReachable;
    for (unsigned c = 0x21; c < 0x7F; ++c) itReachable.insert(KeyLabelFor(KeyLayout::IT, (unsigned char)c));
    for (const char32_t* w = itWanted; *w; ++w)
        if (!itReachable.count(*w)) { std::fprintf(stderr, "unreachable Italian character U+%04X\n", (unsigned)*w); return 1; }
    Require(game::KeyLayoutForLanguage("it") == KeyLayout::IT, "it layout");
    // Spanish (ES) and Latin American: ñ on ;, ¡ ¿ on = +, brackets on the latter via Shift.
    Require(KeyLabelFor(KeyLayout::ES, ';') == 0xF1 && KeyLabelFor(KeyLayout::ES, ':') == 0xD1 && KeyLabelFor(KeyLayout::ES, '\\') == 0xE7, "ES ñ ç");
    Require(KeyLabelFor(KeyLayout::LATAM, ';') == 0xF1 && KeyLabelFor(KeyLayout::LATAM, '\'') == '{' && KeyLabelFor(KeyLayout::LATAM, '"') == '[', "LATAM ñ { [");
    const char32_t esWanted[] = U"º'¡`+çñ´-ª!\"·$%&/()=?¿^*Ç Ñ¨_;:";
    const char32_t laWanted[] = U"|'¡´+}ñ{-°!\"#$%&/()=?¿¨*]Ñ[_;:";
    for (int which = 0; which < 2; ++which) {
        const KeyLayout l = which ? KeyLayout::LATAM : KeyLayout::ES;
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(l, (unsigned char)c));
        for (const char32_t* w = which ? laWanted : esWanted; *w; ++w)
            if (*w != U' ' && !r.count(*w)) { std::fprintf(stderr, "unreachable %s character U+%04X\n", which ? "Latin American" : "Spanish", (unsigned)*w); return 1; }
    }
    Require(game::KeyLayoutForLanguage("es") == KeyLayout::ES && game::KeyLayoutForLanguage("es-MX") == KeyLayout::LATAM, "es layouts");
    // Telugu InScript: k is క (typed with Shift: ఖ; the label of the position stays క), the d key is the virama, every consonant of the language is on some key, labels and typed characters agree.
    Require(KeyLabelFor(KeyLayout::TE_INSCRIPT, 'k') == 0xC15 && KeyLabelFor(KeyLayout::TE_INSCRIPT, 'K') == 0xC15 && KeyLabelFor(KeyLayout::TE_INSCRIPT, 'd') == 0xC4D, "TE keys");
    Require(game::KeyTypedFor(KeyLayout::TE_INSCRIPT, 'k', 'K', false) == 0xC15 && game::KeyTypedFor(KeyLayout::TE_INSCRIPT, 'k', 'K', true) == 0xC16, "TE shift");
    Require(game::KeyTypedFor(KeyLayout::TE_INSCRIPT, '1', '!', false) == 0xC67 && game::KeyTypedFor(KeyLayout::TE_INSCRIPT, '3', '#', true) == '#', "TE digits");
    {
        std::set<uint32_t> teReachable;
        // what each key types on both levels (a key is (US plain, US shifted))
        const char* keys = "`~1!2@3#4$5%6^7&8*9(0)-_=+qQwWeErRtTyYuUiIoOpP[{]}aAsSdDfFgGhHjJkKlL;:'\"zZxXcCvVbBnNmM,<.>/?";
        for (const char* k = keys; k[0] && k[1]; k += 2) for (bool shift : {false, true}) teReachable.insert(game::KeyTypedFor(KeyLayout::TE_INSCRIPT, (unsigned char)k[0], (unsigned char)k[1], shift));        for (uint32_t cp = 0xC05; cp <= 0xC39; ++cp) {   // the letters of the block (the InScript layout has no key for the rare ౘ ౙ ... outside it)
            if (cp == 0xC0D || cp == 0xC11 || cp == 0xC29 || cp == 0xC34 || cp == 0xC0C) continue;  // unassigned or ఌ (no key)
            if (!teReachable.count(cp)) { std::fprintf(stderr, "unreachable Telugu character U+%04X\n", (unsigned)cp); return 1; }
        }
        for (uint32_t cp : {0xC3Eu, 0xC3Fu, 0xC40u, 0xC41u, 0xC42u, 0xC43u, 0xC46u, 0xC47u, 0xC48u, 0xC4Au, 0xC4Bu, 0xC4Cu, 0xC4Du, 0xC01u, 0xC02u, 0xC03u})
            if (!teReachable.count(cp)) { std::fprintf(stderr, "unreachable Telugu sign U+%04X\n", (unsigned)cp); return 1; }
    }
    Require(game::KeyLayoutForLanguage("te") == KeyLayout::TE_INSCRIPT, "te layout");
    // jv: US caps; the Drill types the `id javanese` script layout by position
    Require(game::KeyLayoutForLanguage("jv") == KeyLayout::US, "jv caps are US");
    Require(game::KeyScriptCodepointFor("jv", 'k') == 0xA98F && game::KeyScriptCodepointFor("jv", 'K') == 0xA991 && game::KeyScriptCodepointFor("jv", 'a') == 0xA9BB &&
            game::KeyScriptCodepointFor("jv", '?') == 0 && game::KeyScriptCodepointFor("de", 'k') == 0, "jv script layout");
    Require(game::KeyLayoutForLanguage("zh") == KeyLayout::US && game::KeyLayoutForLanguage("yue") == KeyLayout::US && game::KeyLayoutForLanguage("wuu") == KeyLayout::US, "zh/yue/wuu use the US layout");
    // Japanese JIS: @ [ ] : on the [ ] \\ ' positions, shifted digit row moved by one.
    Require(KeyLabelFor(KeyLayout::JIS, '[') == '@' && KeyLabelFor(KeyLayout::JIS, ']') == '[' && KeyLabelFor(KeyLayout::JIS, '\\') == ']' && KeyLabelFor(KeyLayout::JIS, '\'') == ':', "JIS brackets");
    Require(KeyLabelFor(KeyLayout::JIS, '@') == '"' && KeyLabelFor(KeyLayout::JIS, '^') == '&' && KeyLabelFor(KeyLayout::JIS, '&') == '\'' && KeyLabelFor(KeyLayout::JIS, '_') == '=' && KeyLabelFor(KeyLayout::JIS, ':') == '+', "JIS shifted");
    Require(KeyLabelFor(KeyLayout::JIS, 'q') == 'Q' && game::KeyTypedFor(KeyLayout::JIS, 'a', 'A', true) == 'A' && game::KeyTypedFor(KeyLayout::JIS, '0', ')', true) == 0, "JIS letters");
    {
        const char32_t jisWanted[] = U"^@[];:]-\"&'()=~`{}+*<>?,./!#$%";  // _ and \ / ¥ sit on the extra JIS keys (ro, yen) that have no US position
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(KeyLayout::JIS, (unsigned char)c));
        for (const char32_t* w = jisWanted; *w; ++w)
            if (!r.count(*w)) { std::fprintf(stderr, "unreachable JIS character U+%04X\n", (unsigned)*w); return 1; }
    }
    Require(game::KeyLayoutForLanguage("ja") == KeyLayout::JIS, "ja layout");
    // Nigerian: Yoruba has ẹ ọ ṣ on Q X V; Hausa stays US and gets ɓ ɗ ƙ ƴ on AltGr + b d k y.
    Require(game::KeyLayoutForLanguage("yo") == KeyLayout::NG_YORUBA && game::KeyLayoutForLanguage("ha") == KeyLayout::US, "ng layouts");
    Require(KeyLabelFor(KeyLayout::NG_YORUBA, 'q') == 0x1EB8 && KeyLabelFor(KeyLayout::NG_YORUBA, 'v') == 0x1E62 && KeyLabelFor(KeyLayout::NG_YORUBA, 'a') == 'A', "yo labels");
    Require(KeyTypedFor(KeyLayout::NG_YORUBA, 'x', 'X', false) == 0x1ECD && KeyTypedFor(KeyLayout::NG_YORUBA, 'x', 'X', true) == 0x1ECC &&
            KeyTypedFor(KeyLayout::NG_YORUBA, 'v', 'V', false) == 0x1E63 && KeyTypedFor(KeyLayout::NG_YORUBA, 'q', 'Q', false) == 0x1EB9 &&
            KeyTypedFor(KeyLayout::NG_YORUBA, 'a', 'A', false) == 'a', "yo typed");
    Require(game::KeyAltGrTypedFor("ha", 'b', false) == 0x253 && game::KeyAltGrTypedFor("ha", 'k', true) == 0x198 && game::KeyAltGrTypedFor("ha", 'a', false) == 0 &&
            game::KeyAltGrTypedFor("yo", 'b', false) == 0, "ha altgr");
    // Romanian Standard: ă î â on [ ] \\, ș ț on ; ' (comma below)
    Require(KeyLabelFor(KeyLayout::RO, '[') == 0x103 && KeyLabelFor(KeyLayout::RO, ']') == 0xEE && KeyLabelFor(KeyLayout::RO, '\\') == 0xE2, "RO ă î â");
    Require(KeyLabelFor(KeyLayout::RO, ';') == 0x219 && KeyLabelFor(KeyLayout::RO, '\'') == 0x21B && KeyLabelFor(KeyLayout::RO, '"') == 0x21A, "RO ș ț");
    Require(KeyTypedFor(KeyLayout::RO, 's', 'S', false) == 's' && KeyTypedFor(KeyLayout::RO, '[', '{', true) == 0x102, "RO typed");
    Require(game::KeyLayoutForLanguage("ro") == KeyLayout::RO, "ro layout");
    // Turkish Q: dotted / dotless i, s-cedilla, g-breve, u/o-umlaut, c-cedilla reachable; typed values per position
    {
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(KeyLayout::TR, (unsigned char)c));
        for (const char32_t* w = U"\"*-,.;:?_'^+%&/()=\xE9\x11F\x11E\xFC\xDC\x15F\x15E\x130\xF6\xD6\xE7\xC7I"; *w; ++w)
            if (!r.count(*w)) { std::fprintf(stderr, "unreachable Turkish character U+%04X\n", (unsigned)*w); return 1; }
        Require(KeyTypedFor(KeyLayout::TR, 'i', 'I', false) == 0x131 && KeyTypedFor(KeyLayout::TR, 'i', 'I', true) == 'I', "TR dotless i / I");
        Require(KeyTypedFor(KeyLayout::TR, '\'', '"', false) == 'i' && KeyTypedFor(KeyLayout::TR, '\'', '"', true) == 0x130, "TR dotted i / I-dot");
        Require(KeyTypedFor(KeyLayout::TR, ';', ':', false) == 0x15F && KeyTypedFor(KeyLayout::TR, ';', ':', true) == 0x15E, "TR s-cedilla");
        Require(KeyTypedFor(KeyLayout::TR, '[', '{', false) == 0x11F && KeyTypedFor(KeyLayout::TR, ',', '<', true) == 0xD6, "TR g-breve o-umlaut");
        Require(KeyTypedFor(KeyLayout::TR, 'q', 'Q', false) == 'q' && KeyTypedFor(KeyLayout::TR, 'q', 'Q', true) == 'Q', "TR q");
        Require(game::KeyLayoutForLanguage("tr") == KeyLayout::TR, "tr layout");
    }
    // Georgian: 26 letter positions carry a letter, seven carry a second one on Shift, Latin shifted letters and punctuation stay.
    {
        std::set<uint32_t> ge;
        for (char c = 'a'; c <= 'z'; ++c) { const uint32_t l = KeyLabelFor(KeyLayout::GE, (unsigned char)c); Require(l >= 0x10D0 && l <= 0x10FA, "GE letter"); ge.insert(l); }
        for (const char* c = "WRTSJZC"; *c; ++c) { const uint32_t l = KeyLabelFor(KeyLayout::GE, (unsigned char)*c); Require(l >= 0x10D0 && l <= 0x10FA, "GE shifted letter"); ge.insert(l); }
        Require(ge.size() == 33, "all 33 Mkhedruli letters reachable once");
        Require(KeyLabelFor(KeyLayout::GE, 'E') == 'E' && KeyLabelFor(KeyLayout::GE, ',') == ',', "GE Latin stays");
        Require(game::KeyTypedFor(KeyLayout::GE, 'w', 'W', false) == 0x10EC && game::KeyTypedFor(KeyLayout::GE, 'w', 'W', true) == 0x10ED, "GE w / W");
        Require(game::KeyTypedFor(KeyLayout::GE, 'e', 'E', true) == 'E' && game::KeyTypedFor(KeyLayout::GE, ',', '<', false) == ',', "GE shifted Latin");
        Require(game::KeyLayoutForLanguage("ka") == KeyLayout::GE, "ka layout");
    }
    // Russian (JCUKEN): Cyrillic capitals on the letter positions, Ё on the backquote, typed case follows Shift.
    Require(KeyLabelFor(KeyLayout::RU, 'q') == 0x419 && KeyLabelFor(KeyLayout::RU, 'Q') == 0x419 && KeyLabelFor(KeyLayout::RU, 'z') == 0x42F && KeyLabelFor(KeyLayout::RU, ';') == 0x416 && KeyLabelFor(KeyLayout::RU, '`') == 0x401, "RU letters");
    Require(KeyLabelFor(KeyLayout::RU, '#') == 0x2116 && KeyLabelFor(KeyLayout::RU, '/') == '.' && KeyLabelFor(KeyLayout::RU, '?') == ',' && KeyLabelFor(KeyLayout::RU, '@') == '"', "RU signs");
    Require(game::KeyTypedFor(KeyLayout::RU, 'q', 'Q', false) == 0x439 && game::KeyTypedFor(KeyLayout::RU, 'q', 'Q', true) == 0x419, "RU typed q");
    Require(game::KeyTypedFor(KeyLayout::RU, '[', '{', false) == 0x445 && game::KeyTypedFor(KeyLayout::RU, '[', '{', true) == 0x425, "RU typed [");
    Require(game::KeyTypedFor(KeyLayout::RU, '`', '~', false) == 0x451 && game::KeyTypedFor(KeyLayout::RU, ',', '<', false) == 0x431 && game::KeyTypedFor(KeyLayout::RU, '/', '?', true) == ',', "RU typed ё б ,");
    {
        const char32_t ruWanted[] = U"ЁЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ!\"№;%:?*()_+.,/\\-=1234567890";
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(KeyLayout::RU, (unsigned char)c));
        for (const char32_t* w = ruWanted; *w; ++w) if (!r.count(*w)) { std::fprintf(stderr, "unreachable Russian character U+%04X\n", (unsigned)*w); return 1; }
    }
    Require(game::KeyLayoutForLanguage("ru") == KeyLayout::RU, "ru layout");
    // Korean 2-set: jamo on the letters (ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔ / ㅁㄴㅇㄹㅎㅗㅓㅏㅣ / ㅋㅌㅊㅍㅠㅜㅡ), Shift doubles Q W E R T and widens O P; signs are the US ones.
    {
        const char32_t row1[] = U"ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔ", row2[] = U"ㅁㄴㅇㄹㅎㅗㅓㅏㅣ", row3[] = U"ㅋㅌㅊㅍㅠㅜㅡ";
        const char* r1 = "qwertyuiop"; const char* r2 = "asdfghjkl"; const char* r3 = "zxcvbnm";
        for (int i = 0; r1[i]; ++i) Require(KeyLabelFor(KeyLayout::KO, (unsigned char)r1[i]) == row1[i], "KO row 1");
        for (int i = 0; r2[i]; ++i) Require(KeyLabelFor(KeyLayout::KO, (unsigned char)r2[i]) == row2[i], "KO row 2");
        for (int i = 0; r3[i]; ++i) Require(KeyLabelFor(KeyLayout::KO, (unsigned char)r3[i]) == row3[i], "KO row 3");
        const char32_t shifted[] = U"ㅃㅉㄸㄲㅆ"; const char* sk = "qwert";
        for (int i = 0; sk[i]; ++i) Require(game::KeyTypedFor(KeyLayout::KO, (unsigned char)sk[i], (unsigned char)(sk[i] - 32), true) == shifted[i], "KO shifted");
        Require(game::KeyTypedFor(KeyLayout::KO, 'o', 'O', true) == U'ㅒ' && game::KeyTypedFor(KeyLayout::KO, 'p', 'P', true) == U'ㅖ' && game::KeyTypedFor(KeyLayout::KO, 'a', 'A', true) == U'ㅁ', "KO shift o p a");
        Require(game::KeyTypedFor(KeyLayout::KO, 'q', 'Q', false) == U'ㅂ' && game::KeyTypedFor(KeyLayout::KO, '1', '!', true) == '!', "KO unshifted / digits");
        Require(!game::KeyLabelDiffers(KeyLayout::KO, '1') && !game::KeyLabelDiffers(KeyLayout::KO, ';') && game::KeyLabelDiffers(KeyLayout::KO, 'a'), "KO signs stay");
        Require(game::KeyLayoutForLanguage("ko") == KeyLayout::KO, "ko layout");
    }
    // Portuguese (pt-PT ISO) and Brazilian (ABNT2): ç on ;, dead accents on four keys, « » only in Portugal.
    {
        const char32_t ptWanted[] = U"\\'«+´~çº-|!\"#$%&/()=?»*`^ªÇ;:_,.";
        const char32_t brWanted[] = U"'!@#$%¨&*()-_=+´`[{]}çÇ~^;:,<.>\"";
        for (int which = 0; which < 2; ++which) {
            std::set<uint32_t> r;
            for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(which ? KeyLayout::PTBR : KeyLayout::PT, (unsigned char)c));
            for (const char32_t* w = which ? brWanted : ptWanted; *w; ++w)
                if (!r.count(*w)) { std::fprintf(stderr, "unreachable %s character U+%04X\n", which ? "Brazilian" : "Portuguese", (unsigned)*w); return 1; }
        }
        Require(KeyLabelFor(KeyLayout::PT, ';') == 0xE7 && KeyLabelFor(KeyLayout::PT, '\\') == '~' && KeyLabelFor(KeyLayout::PT, '\'') == 0xBA, "PT ç ~ º");
        Require(KeyLabelFor(KeyLayout::PTBR, ';') == 0xE7 && KeyLabelFor(KeyLayout::PTBR, '[') == 0xB4 && KeyLabelFor(KeyLayout::PTBR, '\'') == '~' && KeyLabelFor(KeyLayout::PTBR, '/') == ';', "PTBR ç ´ ~");
        Require(KeyTypedFor(KeyLayout::PTBR, ';', ':', true) == 0xC7 && KeyTypedFor(KeyLayout::PT, 'a', 'A', false) == 'a', "pt typed");
        Require(game::KeyLayoutForLanguage("pt") == KeyLayout::PT && game::KeyLayoutForLanguage("pt-BR") == KeyLayout::PTBR, "pt layouts");
    }
    {   // Tamil InScript (s36): the letters the Drill's cells are typed with sit where `in tam` puts them
        const KeyLayout t = KeyLayout::TAMIL;
        Require(KeyLabelFor(t, 'k') == 0xB95 && KeyLabelFor(t, 'l') == 0xBA4 && KeyLabelFor(t, ';') == 0xB9A && KeyLabelFor(t, '\'') == 0xB9F, "Tamil home row");
        Require(KeyLabelFor(t, 'd') == 0xBCD && KeyLabelFor(t, 'D') == 0xB85 && KeyLabelFor(t, 'J') == 0xBB1 && KeyLabelFor(t, ',') == ',' && KeyLabelFor(t, '<') == 0xBB7, "Tamil levels");
        Require(KeyLabelFor(t, 'y') == 0 && KeyLabelFor(t, '[') == 0, "Tamil empty positions");
        Require(game::KeyTypedFor(t, 'a', 'A', false) == 0xBCB && game::KeyTypedFor(t, 'a', 'A', true) == 0xB93 && game::KeyTypedFor(t, '2', '@', true) == '2' && game::KeyTypedFor(t, 'v', 'v', true) == 0xBA9 && game::KeyTypedFor(t, 'v', 'V', true) == 0xBA9, "Tamil typed");
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) r.insert(KeyLabelFor(t, (unsigned char)c));
        // every Tamil letter, vowel sign and sign of the Drill cells (todi18n lang/ta.toml) is on some key
        const char32_t wanted[] = U"கசடதபறஙஞணநமனயரலவழளஜஷஸஹஅஆஇஈஉஊஎஏஐஒஓஔாிீுூெேைொோௌ்ஃ";
        for (const char32_t* w = wanted; *w; ++w) if (!r.count(*w)) { std::fprintf(stderr, "unreachable Tamil character U+%04X\n", (unsigned)*w); return 1; }
        Require(game::KeyLayoutForLanguage("ta") == t, "ta layout");
    }
    {   // Bengali InScript: every letter of lang/bn.toml (the ones the layout has a key for) is reachable, typed with or without Shift
        Require(game::KeyLayoutForLanguage("bn") == KeyLayout::BN, "bn layout");
        Require(KeyLabelFor(KeyLayout::BN, 'k') == 0x0995 && KeyLabelFor(KeyLayout::BN, 'K') == 0x0995 && KeyLabelFor(KeyLayout::BN, 'd') == 0x09CD, "BN ক ্ (an upper-case letter names the key)");
        Require(game::KeyTypedFor(KeyLayout::BN, 'k', 'K', false) == 0x0995 && game::KeyTypedFor(KeyLayout::BN, 'k', 'k', true) == 0x0996 && game::KeyTypedFor(KeyLayout::BN, 'k', 'K', true) == 0x0996, "BN typed ক খ");
        Require(game::KeyTypedFor(KeyLayout::BN, 'z', 'Z', false) == 'z' && game::KeyTypedFor(KeyLayout::BN, 'z', 'z', true) == 'Z', "BN z stays Latin");
        Require(!game::KeyLabelDiffers(KeyLayout::BN, 'z') && !game::KeyLabelDiffers(KeyLayout::BN, ',') && game::KeyLabelDiffers(KeyLayout::BN, '/'), "BN unchanged keys");
        std::set<uint32_t> r;
        const char* plain = "`1234567890-=qwertyuiop[]\\asdfghjkl;'zxcvbnm,./", *shifted = "~!@#$%^&*()_+QWERTYUIOP{}|ASDFGHJKL:\"ZXCVBNM<>?";
        for (int i = 0; plain[i]; ++i) { r.insert(game::KeyTypedFor(KeyLayout::BN, (unsigned char)plain[i], (unsigned char)shifted[i], false)); r.insert(game::KeyTypedFor(KeyLayout::BN, (unsigned char)plain[i], (unsigned char)shifted[i], true)); }
        for (uint32_t cp = 0x0995; cp <= 0x09B9; ++cp) {  // the consonants (no ৰ ৱ ঴ ঽ ... on the layout)
            const bool consonant = cp <= 0x09A8 || (cp >= 0x09AA && cp <= 0x09B0) || cp == 0x09B2 || cp >= 0x09B6;
            if (consonant && !r.count(cp)) { std::fprintf(stderr, "unreachable Bengali consonant U+%04X\n", (unsigned)cp); return 1; }
        }
        for (uint32_t cp : {0x0985u, 0x0986u, 0x0987u, 0x0989u, 0x098Fu, 0x0993u, 0x09BEu, 0x09BFu, 0x09C1u, 0x09C7u, 0x09CBu, 0x09CDu, 0x09BCu, 0x0982u, 0x0981u, 0x09DFu, 0x09E6u, 0x09EFu})
            if (!r.count(cp)) { std::fprintf(stderr, "unreachable Bengali character U+%04X\n", (unsigned)cp); return 1; }
    }
    // Persian (ISIRI 9147): ض on Q, ش on A, ظ on Z; the letters of the Drill (fa.lang) are all typed by some key; digits are Persian.
    Require(KeyLabelFor(KeyLayout::FA, 'q') == 0x636 && KeyLabelFor(KeyLayout::FA, 'A') == 0x634 && KeyLabelFor(KeyLayout::FA, 'z') == 0x638, "FA letters");
    Require(KeyLabelFor(KeyLayout::FA, '[') == 0x62C && KeyLabelFor(KeyLayout::FA, ']') == 0x686 && KeyLabelFor(KeyLayout::FA, '\\') == 0x67E && KeyLabelFor(KeyLayout::FA, ';') == 0x6A9 && KeyLabelFor(KeyLayout::FA, '\'') == 0x6AF, "FA brackets row");
    Require(KeyLabelFor(KeyLayout::FA, '1') == 0x6F1 && KeyLabelFor(KeyLayout::FA, '0') == 0x6F0 && KeyLabelFor(KeyLayout::FA, '(') == ')' && KeyLabelFor(KeyLayout::FA, '?') == 0x61F, "FA digits, mirrored parentheses");
    Require(game::KeyLayoutForLanguage("fa") == KeyLayout::FA, "fa layout");
    {
        std::set<uint32_t> typed;
        for (unsigned c = 0x21; c < 0x7F; ++c) {
            const unsigned char plain = (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
            typed.insert(game::KeyTypedFor(KeyLayout::FA, plain, (unsigned char)(plain >= 'a' && plain <= 'z' ? plain - 32 : plain), false));
            typed.insert(game::KeyTypedFor(KeyLayout::FA, plain, (unsigned char)(plain >= 'a' && plain <= 'z' ? plain - 32 : plain), true));
        }
        const char32_t faWanted[] = U"ابپتثجچحخدذرزژسشصضطظعغفقکگلمنهویئآؤء";
        for (const char32_t* w = faWanted; *w; ++w)
            if (!typed.count(*w)) { std::fprintf(stderr, "unreachable Persian letter U+%04X\n", (unsigned)*w); return 1; }
        Require(game::KeyTypedFor(KeyLayout::FA, 'q', 'Q', false) == 0x636 && game::KeyTypedFor(KeyLayout::FA, 'h', 'H', true) == 0x622, "FA typed");
    }
    // Devanagari InScript (hi, mr): every letter of both profiles is typed by some position, a and A are different keys, the digit row types digits.
    Require(game::KeyLayoutForLanguage("hi") == KeyLayout::DEVA && game::KeyLayoutForLanguage("mr") == KeyLayout::DEVA, "hi / mr layout");
    Require(game::KeyTypedFor(KeyLayout::DEVA, 'a', 'A', false) == 0x94B && game::KeyTypedFor(KeyLayout::DEVA, 'a', 'A', true) == 0x913, "InScript a / A");
    Require(game::KeyTypedFor(KeyLayout::DEVA, 'k', 'K', false) == 0x915 && game::KeyTypedFor(KeyLayout::DEVA, ',', '<', true) == 0x937, "InScript k / shift ,");
    Require(KeyLabelFor(KeyLayout::DEVA, 'A') == 0x94B && KeyLabelFor(KeyLayout::DEVA, '1') == 0x967 && KeyLabelFor(KeyLayout::DEVA, '-') == '-' && game::KeyLabelDiffers(KeyLayout::DEVA, 'q'), "InScript labels");
    {
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) {
            r.insert(KeyLabelFor(KeyLayout::DEVA, (unsigned char)c));
            if (c >= 'a' && c <= 'z') r.insert(game::KeyTypedFor(KeyLayout::DEVA, (unsigned char)c, (unsigned char)(c - 32), true));
        }
        for (const char32_t* w = U"ँंअआइईउऊएऐओऔकखगघचछजझञटठडढणतथदधनपफबभमयरलळवशषसहािीुूेैोौ्"; *w; ++w)
            if (!r.count(*w)) { std::fprintf(stderr, "unreachable Devanagari character U+%04X\n", (unsigned)*w); return 1; }
    }
    // Urdu / Shahmukhi: every letter of lang/ur.lang is typed by some key (plain or Shift) and labelled; digits and marks type nothing.
    {
        const char32_t urLetters[] = U"بپتٹجچحخسشصضطعغفقکگلمنہثظاآدڈذرڑزژوےںءؤھئی";
        std::set<uint32_t> typed;
        for (unsigned c = 'a'; c <= 'z'; ++c) for (int sh = 0; sh < 2; ++sh) typed.insert(game::KeyTypedFor(KeyLayout::URDU, (unsigned char)c, (unsigned char)(c - 32), sh != 0));
        for (const char32_t* w = urLetters; *w; ++w)
            if (!typed.count(*w)) { std::fprintf(stderr, "unreachable Urdu letter U+%04X\n", (unsigned)*w); return 1; }
        Require(KeyLabelFor(KeyLayout::URDU, 'q') == 0x642 && KeyLabelFor(KeyLayout::URDU, 'A') == 0x627 && game::KeyTypedFor(KeyLayout::URDU, 'a', 'A', true) == 0x622 && KeyLabelFor(KeyLayout::URDU, '5') == '5', "URDU labels");
        Require(game::KeyTypedFor(KeyLayout::URDU, '1', '!', false) == 0 && game::KeyTypedFor(KeyLayout::URDU, 'e', 'E', true) == 0, "URDU digits and mark keys type nothing");
        Require(game::KeyLayoutForLanguage("ur") == KeyLayout::URDU && game::KeyLayoutForLanguage("pa") == KeyLayout::URDU, "ur/pa layout");
    }
    // Arabic 101: the letters of the three Arabic languages are all typed by some position, ض on Q, shifted levels hold vowel marks.
    Require(KeyLabelFor(KeyLayout::AR, 'q') == 0x636 && KeyLabelFor(KeyLayout::AR, 'Q') == 0x636 && KeyTypedFor(KeyLayout::AR, 'q', 'Q', true) == 0x64E && KeyLabelFor(KeyLayout::AR, '`') == 0x630 && KeyLabelFor(KeyLayout::AR, 'h') == 0x627 && KeyTypedFor(KeyLayout::AR, 'h', 'H', true) == 0x623, "AR letters");
    Require(KeyLabelFor(KeyLayout::AR, '(') == ')' && KeyLabelFor(KeyLayout::AR, '1') == '1' && KeyLabelFor(KeyLayout::AR, '?') == 0x61F, "AR signs");
    Require(KeyTypedFor(KeyLayout::AR, 'h', 'H', true) == 0x623 && KeyTypedFor(KeyLayout::AR, 'h', 'H', false) == 0x627, "AR typed");
    {
        std::set<uint32_t> r;
        for (unsigned c = 0x21; c < 0x7F; ++c) { r.insert(KeyLabelFor(KeyLayout::AR, (unsigned char)c)); r.insert(KeyTypedFor(KeyLayout::AR, (unsigned char)c, (unsigned char)(c >= 'a' && c <= 'z' ? c - 32 : c), true)); }
        // every letter of ar.lang / arz.lang / apc.lang (U+0621 ... U+064A without tatweel) except the ones the layout does not have
        for (const char32_t* lp = U"\u0621\u0622\u0623\u0624\u0625\u0626\u0627\u0628\u0629\u062A\u062B\u062C\u062D\u062E\u062F\u0630\u0631\u0632\u0633\u0634\u0635\u0636\u0637\u0638\u0639\u063A\u0641\u0642\u0643\u0644\u0645\u0646\u0647\u0648\u0649\u064A"; *lp; ++lp)
            if (!r.count(*lp)) { std::fprintf(stderr, "unreachable Arabic letter U+%04X\n", (unsigned)*lp); return 1; }
    }
    Require(game::KeyLayoutForLanguage("ar") == KeyLayout::AR && game::KeyLayoutForLanguage("arz") == KeyLayout::AR && game::KeyLayoutForLanguage("apc") == KeyLayout::AR, "ar layouts");
    // Telugu: Shift on a letter key picks the second letter, also when the caller hands over the shifted letter as the scancode table does
    Require(game::KeyTypedFor(KeyLayout::TE_INSCRIPT, 'k', 'k', true) == 0xC16, "TE shift, lower-case shifted char");
    // the shifted level drawn small on the caps: digits/punctuation yes, plain capitals no
    Require(game::KeyShiftLabelFor(KeyLayout::DE, '1') == '!' && game::KeyShiftLabelFor(KeyLayout::DE, 'q') == 0, "DE shifted label");
    Require(game::KeyShiftLabelFor(KeyLayout::RU, 'q') == 0 && game::KeyShiftLabelFor(KeyLayout::TR, 'i') == 0 && game::KeyShiftLabelFor(KeyLayout::TR, '\'') == 0, "RU/TR capitals not repeated");
    Require(game::KeyShiftLabelFor(KeyLayout::DEVA, 'a') != 0 && game::KeyShiftLabelFor(KeyLayout::AR, 'q') != 0 && game::KeyShiftLabelFor(KeyLayout::KO, 'q') == 0x3143, "script layouts show the second level");
    std::puts("key_layout_test ok");
    return 0;
}
