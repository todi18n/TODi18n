#include "game/key_layout.h"
#include "game/typing_rules.h"

#include <cctype>
#include <cstring>

namespace game {

namespace {
// German layout (QWERTZ, DIN 2137): the character at the position of each US character.
uint32_t German(unsigned char c) {
    switch (c) {
    // unshifted level
    case '`': return '^';
    case '-': return 0xDF;   // ß
    case '=': return 0xB4;   // ´ (dead key)
    case '[': return 0xFC;   // ü
    case ']': return '+';
    case '\\': return '#';
    case ';': return 0xF6;   // ö
    case '\'': return 0xE4;  // ä
    case '/': return '-';
    case 'y': return 'z';
    case 'z': return 'y';
    // shifted level
    case '~': return 0xB0;   // °
    case '@': return '"';
    case '#': return 0xA7;   // §
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return '`';
    case '{': return 0xDC;   // Ü
    case '}': return '*';
    case '|': return '\'';
    case ':': return 0xD6;   // Ö
    case '"': return 0xC4;   // Ä
    case '<': return ';';
    case '>': return ':';
    case '?': return '_';
    case 'Y': return 'Z';
    case 'Z': return 'Y';
    default: return c;       // digits row, the other letters, ! $ % , . stay
    }
}

// French layout (AZERTY, NF Z71-300): the character at the position of each US character. Letters are looked up by their lower-case
// position (the caller upper-cases them), so the M position gives "," and the ; position gives M.
uint32_t French(unsigned char c) {
    switch (c) {
    // unshifted level
    case '`': return 0xB2;   // ²
    case '1': return '&';
    case '2': return 0xE9;   // é
    case '3': return '"';
    case '4': return '\'';
    case '5': return '(';
    case '6': return '-';
    case '7': return 0xE8;   // è
    case '8': return '_';
    case '9': return 0xE7;   // ç
    case '0': return 0xE0;   // à
    case '-': return ')';
    case 'q': return 'a';
    case 'w': return 'z';
    case 'a': return 'q';
    case 'z': return 'w';
    case '[': return '^';    // dead key
    case ']': return '$';
    case '\\': return '*';
    case ';': return 'm';
    case '\'': return 0xF9;  // ù
    case 'm': return ',';
    case ',': return ';';
    case '.': return ':';
    case '/': return '!';
    // shifted level
    case '!': return '1';
    case '@': return '2';
    case '#': return '3';
    case '$': return '4';
    case '%': return '5';
    case '^': return '6';
    case '&': return '7';
    case '*': return '8';
    case '(': return '9';
    case ')': return '0';
    case '_': return 0xB0;   // °
    case '{': return 0xA8;   // ¨ (dead key)
    case '}': return 0xA3;   // £
    case '|': return 0xB5;   // µ
    case ':': return 'M';
    case '"': return '%';
    case '<': return '.';
    case '>': return '/';
    case '?': return 0xA7;   // §
    default: return c;       // = + and Shift-` have no other label
    }
}

// Italian layout (QWERTY, CEI 1990): the character at the position of each US character; letters stay where they are.
uint32_t Italian(unsigned char c) {
    switch (c) {
    // unshifted level
    case '`': return '\\';
    case '-': return '\'';
    case '=': return 0xEC;   // ì
    case '[': return 0xE8;   // è
    case ']': return '+';
    case '\\': return 0xF9; // ù
    case ';': return 0xF2;   // ò
    case '\'': return 0xE0;  // à
    case '/': return '-';
    // shifted level
    case '~': return '|';
    case '@': return '"';
    case '#': return 0xA3;   // £
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return '^';
    case '{': return 0xE9;   // é
    case '}': return '*';
    case '|': return 0xA7;   // §
    case ':': return 0xE7;   // ç
    case '"': return 0xB0;   // °
    case '<': return ';';
    case '>': return ':';
    case '?': return '_';
    default: return c;       // digits row, letters, ! $ % , . stay
    }
}

// Spanish ISO layout (es-ES): ñ right of L, dead acute ´ right of ñ, dead grave ` right of P.
uint32_t Spanish(unsigned char c) {
    switch (c) {
    case '`': return 0xBA;   // º
    case '-': return '\'';
    case '=': return 0xA1;   // ¡
    case '[': return '`';    // dead key
    case ']': return '+';
    case '\\': return 0xE7; // ç
    case ';': return 0xF1;   // ñ
    case '\'': return 0xB4;  // ´ (dead key)
    case '/': return '-';
    case '~': return 0xAA;   // ª
    case '@': return '"';
    case '#': return 0xB7;   // ·
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return 0xBF;   // ¿
    case '{': return '^';    // dead key
    case '}': return '*';
    case '|': return 0xC7;   // Ç
    case ':': return 0xD1;   // Ñ
    case '"': return 0xA8;   // ¨ (dead key)
    case '<': return ';';
    case '>': return ':';
    case '?': return '_';
    default: return c;
    }
}

// Latin American layout (es-419 / es-MX): ñ right of L, { } as the keys right of it, dead acute right of P.
uint32_t LatinAmerican(unsigned char c) {
    switch (c) {
    case '`': return '|';
    case '-': return '\'';
    case '=': return 0xA1;   // ¡
    case '[': return 0xB4;   // ´ (dead key)
    case ']': return '+';
    case '\\': return '}';
    case ';': return 0xF1;   // ñ
    case '\'': return '{';
    case '/': return '-';
    case '~': return 0xB0;   // °
    case '@': return '"';
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return 0xBF;   // ¿
    case '{': return 0xA8;   // ¨ (dead key)
    case '}': return '*';
    case '|': return ']';
    case ':': return 0xD1;   // Ñ
    case '"': return '[';
    case '<': return ';';
    case '>': return ':';
    case '?': return '_';
    default: return c;
    }
}
// The shifted level of the letter positions (the argument is the US lower-case letter): vowel marks, hamza forms, lam-alef ligatures, signs.
uint32_t ArabicShifted(unsigned char c) {
    switch (c) {
    case 'q': return 0x64E;   // fatha
    case 'w': return 0x64B;   // fathatan
    case 'e': return 0x64F;   // damma
    case 'r': return 0x64C;   // dammatan
    case 't': return 0xFEF9;  // لإ
    case 'y': return 0x625;   // إ
    case 'u': return '`';
    case 'i': return 0xF7;    // ÷
    case 'o': return 0xD7;    // ×
    case 'p': return 0x61B;   // ؛
    case 'a': return 0x650;   // kasra
    case 's': return 0x64D;   // kasratan
    case 'd': return ']';
    case 'f': return '[';
    case 'g': return 0xFEF7;  // لأ
    case 'h': return 0x623;   // أ
    case 'j': return 0x640;   // tatweel
    case 'k': return 0x60C;   // ،
    case 'l': return '/';
    case 'z': return '~';
    case 'x': return 0x652;   // sukun
    case 'c': return '}';
    case 'v': return '{';
    case 'b': return 0xFEF5;  // لآ
    case 'n': return 0x622;   // آ
    case 'm': return '\'';
    default: return 0;
    }
}

// The shifted level of the letter positions (lower-case letter = the position).
uint32_t DevanagariShiftedLetter(unsigned char c) {
    switch (c) {
    case 'q': return 0x914;
    case 'w': return 0x910;
    case 'e': return 0x906;
    case 'r': return 0x908;
    case 't': return 0x90A;
    case 'y': return 0x92D;
    case 'u': return 0x919;
    case 'i': return 0x918;
    case 'o': return 0x927;
    case 'p': return 0x91D;
    case 'a': return 0x913;
    case 's': return 0x90F;
    case 'd': return 0x905;
    case 'f': return 0x907;
    case 'g': return 0x909;
    case 'h': return 0x92B;
    case 'j': return 0x931;
    case 'k': return 0x916;
    case 'l': return 0x925;
    case 'z': return 0x90E;
    case 'x': return 0x901;
    case 'c': return 0x923;
    case 'v': return 0x929;
    case 'b': return 0x934;
    case 'n': return 0x933;
    case 'm': return 0x936;
    default: return 0;
    }
}
// Devanagari InScript (Hindi, Marathi; X11 layout `in` variant `deva`, Windows "Devanagari - INSCRIPT"): the same key positions for both
// levels; the tutorial names a letter position by its capital, so A..Z label the unshifted level, the shifted letters are typed only (KeyTypedFor). The digit row types Devanagari digits
// (the shifted digits stay ASCII there, as in the X11 layout).
uint32_t Devanagari(unsigned char c) {
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);  // the tutorial names a letter position by its capital: the unshifted level
    switch (c) {
    // unshifted level
    case '`': return 0x94A;  case '1': return 0x967; case '2': return 0x968; case '3': return 0x969; case '4': return 0x96A; case '5': return 0x96B;
    case '6': return 0x96C;  case '7': return 0x96D; case '8': return 0x96E; case '9': return 0x96F; case '0': return 0x966;
    case '=': return 0x943;  // vowel sign vocalic R
    case 'q': return 0x94C; case 'w': return 0x948; case 'e': return 0x93E; case 'r': return 0x940; case 't': return 0x942;
    case 'y': return 0x92C; case 'u': return 0x939; case 'i': return 0x917; case 'o': return 0x926; case 'p': return 0x91C;
    case '[': return 0x921; case ']': return 0x93C;  // nukta
    case '\\': return 0x949;
    case 'a': return 0x94B; case 's': return 0x947; case 'd': return 0x94D; case 'f': return 0x93F; case 'g': return 0x941;
    case 'h': return 0x92A; case 'j': return 0x930; case 'k': return 0x915; case 'l': return 0x924; case ';': return 0x91A; case '\'': return 0x91F;
    case 'z': return 0x946; case 'x': return 0x902; case 'c': return 0x92E; case 'v': return 0x928; case 'b': return 0x935; case 'n': return 0x932;
    case 'm': return 0x938; case '/': return 0x92F;
    // shifted level
    case '~': return 0x912; case '!': return 0x90D; case '@': return 0x945;
    case '_': return 0x903; case '+': return 0x90B;
    case '{': return 0x922; case '}': return 0x91E; case '|': return 0x911;
    case ':': return 0x91B; case '\"': return 0x920;
    case '<': return 0x937; case '>': return 0x964; case '?': return 0x95F;
    default: return c;       // - , . and the shifted digits # $ % ^ & * ( ) stay ASCII
    }
}
// Telugu InScript (X layout in(tel)); a lower-case letter is the base level of its position, an upper-case letter the Shift level: consonants and signs on the base level, the independent vowels and aspirated consonants on Shift.
// Keys the layout defines on one level only (digits, ] V B . ...) give the same on both. Combining signs are drawn on a dotted circle.
uint32_t TeluguInScript(unsigned char c) {
    switch (c) {
    case '`': return 0xC4A; case '~': return 0xC12;
    case '1': case '!': return 0xC67;  case '2': case '@': return 0xC68;
    case '3': return 0xC69;  case '4': return 0xC6A;  case '5': return 0xC6B;  case '6': return 0xC6C;
    case '7': return 0xC6D;  case '8': return 0xC6E;  case '9': return 0xC6F;  case '0': return 0xC66;
    case '-': return 0xC03;  case '=': return 0xC43;  case '+': return 0xC0B;
    case 'q': return 0xC4C; case 'Q': return 0xC14;  case 'w': return 0xC48; case 'W': return 0xC10;
    case 'e': return 0xC3E; case 'E': return 0xC06;  case 'r': return 0xC40; case 'R': return 0xC08;
    case 't': return 0xC42; case 'T': return 0xC0A;  case 'y': return 0xC2C; case 'Y': return 0xC2D;
    case 'u': return 0xC39; case 'U': return 0xC19;  case 'i': return 0xC17; case 'I': return 0xC18;
    case 'o': return 0xC26; case 'O': return 0xC27;  case 'p': return 0xC1C; case 'P': return 0xC1D;
    case '[': return 0xC21; case '{': return 0xC22;  case ']': case '}': return 0xC1E;
    case 'a': return 0xC4B; case 'A': return 0xC13;  case 's': return 0xC47; case 'S': return 0xC0F;
    case 'd': return 0xC4D; case 'D': return 0xC05;  case 'f': return 0xC3F; case 'F': return 0xC07;
    case 'g': return 0xC41; case 'G': return 0xC09;  case 'h': return 0xC2A; case 'H': return 0xC2B;
    case 'j': return 0xC30; case 'J': return 0xC31;  case 'k': return 0xC15; case 'K': return 0xC16;
    case 'l': return 0xC24; case 'L': return 0xC25;  case ';': return 0xC1A; case ':': return 0xC1B;
    case '\'': return 0xC1F; case '"': return 0xC20;
    case 'z': return 0xC46; case 'Z': return 0xC0E;  case 'x': return 0xC02; case 'X': return 0xC01;
    case 'c': return 0xC2E; case 'C': return 0xC23;  case 'v': case 'V': return 0xC28; case 'b': case 'B': return 0xC35;
    case 'n': return 0xC32; case 'N': return 0xC33;  case 'm': return 0xC38; case 'M': return 0xC36;
    case ',': return ',';   case '<': return 0xC37;  case '.': case '>': return '.';
    case '/': return 0xC2F; case '?': return '@';
    default: return c;       // # $ % ^ & * ( ) _ \ | keep their US character
    }
}

// Persian layout (fa-IR, ISIRI 9147 / Windows "Persian"): the character at the position of each US character. There are no cases: letters (lower or
// upper US letter) name the position's own letter. Shifted symbols follow the standard (brackets and parentheses swap because the text is RTL).
uint32_t Persian(unsigned char c) {
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
    switch (c) {
    case 'q': return 0x636; case 'w': return 0x635; case 'e': return 0x62B; case 'r': return 0x642; case 't': return 0x641; case 'y': return 0x63A;
    case 'u': return 0x639; case 'i': return 0x647; case 'o': return 0x62E; case 'p': return 0x62D; case '[': return 0x62C; case ']': return 0x686;
    case '\\': return 0x67E;
    case 'a': return 0x634; case 's': return 0x633; case 'd': return 0x6CC; case 'f': return 0x628; case 'g': return 0x644; case 'h': return 0x627;
    case 'j': return 0x62A; case 'k': return 0x646; case 'l': return 0x645; case ';': return 0x6A9; case '\'': return 0x6AF;
    case 'z': return 0x638; case 'x': return 0x637; case 'c': return 0x632; case 'v': return 0x631; case 'b': return 0x630; case 'n': return 0x62F;
    case 'm': return 0x626; case ',': return 0x648;
    case '`': return 0x200D;  // ZWJ: the key carries no printed label
    case '1': return 0x6F1; case '2': return 0x6F2; case '3': return 0x6F3; case '4': return 0x6F4; case '5': return 0x6F5;
    case '6': return 0x6F6; case '7': return 0x6F7; case '8': return 0x6F8; case '9': return 0x6F9; case '0': return 0x6F0;
    // shifted level
    case '~': return 0xF7;     // ÷
    case '@': return 0x66C;    // ٬
    case '#': return 0x66B;    // ٫
    case '$': return 0xFDFC;   // ﷼
    case '%': return 0x66A;    // ٪
    case '^': return 0xD7;     // ×
    case '&': return 0x60C;    // ،
    case '(': return ')';
    case ')': return '(';
    case '_': return 0x640;    // ـ
    case '{': return '}';
    case '}': return '{';
    case ':': return ':';
    case '"': return 0x61B;    // ؛
    case '?': return 0x61F;    // ؟
    default: return c;         // - = + ! * . / < > | stay
    }
}
// What Shift gives on the letter keys (marks and the less common letters; no case): the position is named by the lower-case US letter.
uint32_t PersianShiftedLetter(unsigned char lower) {
    switch (lower) {
    case 'q': return 0x64B; case 'w': return 0x64C; case 'e': return 0x64D; case 'r': return 0xFDFC; case 't': return 0x64F; case 'y': return 0x64E;
    case 'u': return 0x650; case 'i': return 0x651; case 'o': return ']'; case 'p': return '[';
    case 'a': return 0x624; case 's': return 0x626; case 'd': return 0x64A; case 'f': return 0x625; case 'g': return 0x623; case 'h': return 0x622;
    case 'j': return 0x629; case 'k': return 0xBB; case 'l': return 0xAB;
    case 'z': return 0x643; case 'x': return 0x653; case 'c': return 0x698; case 'v': return 0x670; case 'b': return 0x200C; case 'n': return 0x654;
    case 'm': return 0x621;
    default: return 0;
    }
}
// Romanian Standard layout (SR 13392, Windows "Romanian (Standard)"): QWERTY with ă î â on [ ] \ and ș ț (comma below) on ; ', „ ” on the
// backquote key; digits and the other punctuation as US. (The legacy and programmer layouts are not drawn.)
uint32_t Romanian(unsigned char c) {
    switch (c) {
    case '`': return 0x201E;  // „
    case '~': return 0x201D;  // ”
    case '[': return 0x103;   // ă
    case '{': return 0x102;   // Ă
    case ']': return 0xEE;    // î
    case '}': return 0xCE;    // Î
    case '\\': return 0xE2;   // â
    case '|': return 0xC2;    // Â
    case ';': return 0x219;   // ș
    case ':': return 0x218;   // Ș
    case '\'': return 0x21B;  // ț
    case '"': return 0x21A;   // Ț
    default: return c;
    }
}

// Japanese JIS keyboard (JIS X 6002, 106/109 keys), the usual keyboard for typing romaji: the digit row is shifted by one symbol
// (Shift-2 is ", Shift-6 &, ...), ^ sits on the = position, @ [ ] on the [ ] \ positions, : on the ' position.
uint32_t Jis(unsigned char c) {
    switch (c) {
    // unshifted level
    case '=': return '^';
    case '[': return '@';
    case ']': return '[';
    case '\\': return ']';
    case '\'': return ':';
    // shifted level
    case '@': return '"';
    case '^': return '&';
    case '&': return '\'';
    case '*': return '(';
    case '(': return ')';
    case '_': return '=';
    case '+': return '~';
    case '{': return '`';
    case '}': return '{';
    case '|': return '}';
    case '"': return '*';
    case ':': return '+';
    default: return c;       // letters, digits, - ; , . / ! # $ % < > ? stay (Shift-0 types nothing, ) keeps its US label)
    }
}

// `id javanese` (X keyboard layout "Javanese"): the aksara Jawa code point at the position of each US character (0: the key types
// the Latin character of the US layout there). Javanese is typed on a US QWERTY keyboard with this layout switched on.
uint32_t JavaneseScript(unsigned char c) {
    switch (c) {
    case '`': return 0xa9de;
    case '~': return 0xa9df;
    case '1': return 0xa9d1;
    case '!': return 0xa9c6;
    case '2': return 0xa9d2;
    case '@': return 0xa9cf;
    case '3': return 0xa9d3;
    case '#': return 0xa9c3;
    case '4': return 0xa9d4;
    case '$': return 0xa9c4;
    case '5': return 0xa9d5;
    case '%': return 0xa9c5;
    case '6': return 0xa9d6;
    case '^': return 0xa9bf;
    case '7': return 0xa9d7;
    case '&': return 0xa9bd;
    case '8': return 0xa9d8;
    case '*': return 0xa9b3;
    case '9': return 0xa9d9;
    case '(': return 0xa9c1;
    case '0': return 0xa9d0;
    case ')': return 0xa9c2;
    case '-': return 0xa98e;
    case '=': return 0xa989;
    case '+': return 0xa98b;
    case 'q': return 0xa990;
    case 'Q': return 0xa9b0;
    case 'w': return 0xa9ae;
    case 'W': return 0xa98d;
    case 'e': return 0xa9bc;
    case 'E': return 0xa98c;
    case 'r': return 0xa9ab;
    case 'R': return 0xa9ac;
    case 't': return 0xa9a0;
    case 'T': return 0xa9a1;
    case 'y': return 0xa9aa;
    case 'Y': return 0xa9be;
    case 'u': return 0xa9b8;
    case 'U': return 0xa9b9;
    case 'i': return 0xa9b6;
    case 'I': return 0xa9b7;
    case 'o': return 0xa9ba;
    case 'O': return 0xa9b4;
    case 'p': return 0xa9a5;
    case 'P': return 0xa9a6;
    case '[': return 0xa9ca;
    case '{': return 0xa9cb;
    case ']': return 0xa9cc;
    case '}': return 0xa9cd;
    case 'a': return 0xa9bb;
    case 'A': return 0xa984;
    case 's': return 0xa9b1;
    case 'S': return 0xa9af;
    case 'd': return 0xa9a2;
    case 'D': return 0xa9a3;
    case 'f': return 0xa99d;
    case 'F': return 0xa99e;
    case 'g': return 0xa992;
    case 'G': return 0xa993;
    case 'h': return 0xa9b2;
    case 'H': return 0xa983;
    case 'j': return 0xa997;
    case 'J': return 0xa999;
    case 'k': return 0xa98f;
    case 'K': return 0xa991;
    case 'l': return 0xa9ad;
    case 'L': return 0xa98a;
    case ';': return 0xa9c7;
    case ':': return 0xa988;
    case '\'': return 0xa9b5;
    case '\\': return 0xa9c0;
    case '|': return 0xa985;
    case 'z': return 0xa994;
    case 'Z': return 0xa981;
    case 'x': return 0xa99a;
    case 'X': return 0xa998;
    case 'c': return 0xa995;
    case 'C': return 0xa996;
    case 'v': return 0xa99b;
    case 'V': return 0xa99c;
    case 'b': return 0xa9a7;
    case 'B': return 0xa9a8;
    case 'n': return 0xa9a4;
    case 'N': return 0xa99f;
    case 'm': return 0xa9a9;
    case 'M': return 0xa980;
    case ',': return 0xa9c8;
    case '<': return 0xa986;
    case '.': return 0xa9c9;
    case '>': return 0xa987;
    case '/': return 0xa982;
    default: return 0;
    }
}

// Arabic 101 (standard Arabic keyboard, xkb "ara"): the character at the position of each US character. A letter position's label is its Arabic letter for
// both US cases (an upper-case letter names the position, as on the caps); its shifted level is ArabicShifted, reached by KeyTypedFor. The digits row keeps Latin digits; Shift+9 / Shift+0 give ) and ( as printed.
uint32_t Arabic(unsigned char c) {
    switch (c) {
    // unshifted level
    case '`': return 0x630;   // ذ
    case 'q': return 0x636;   // ض
    case 'w': return 0x635;   // ص
    case 'e': return 0x62B;   // ث
    case 'r': return 0x642;   // ق
    case 't': return 0x641;   // ف
    case 'y': return 0x63A;   // غ
    case 'u': return 0x639;   // ع
    case 'i': return 0x647;   // ه
    case 'o': return 0x62E;   // خ
    case 'p': return 0x62D;   // ح
    case '[': return 0x62C;   // ج
    case ']': return 0x62F;   // د
    case 'a': return 0x634;   // ش
    case 's': return 0x633;   // س
    case 'd': return 0x64A;   // ي
    case 'f': return 0x628;   // ب
    case 'g': return 0x644;   // ل
    case 'h': return 0x627;   // ا
    case 'j': return 0x62A;   // ت
    case 'k': return 0x646;   // ن
    case 'l': return 0x645;   // م
    case ';': return 0x643;   // ك
    case '\'': return 0x637;  // ط
    case 'z': return 0x626;   // ئ
    case 'x': return 0x621;   // ء
    case 'c': return 0x624;   // ؤ
    case 'v': return 0x631;   // ر
    case 'b': return 0xFEFB;  // لا (one key)
    case 'n': return 0x649;   // ى
    case 'm': return 0x629;   // ة
    case ',': return 0x648;   // و
    case '.': return 0x632;   // ز
    case '/': return 0x638;   // ظ
    // shifted level
    case '~': return 0x651;   // shadda
    case '(': return ')';
    case ')': return '(';
    case '{': return '<';
    case '}': return '>';
    case '"': return '"';
    case '<': return ',';
    case '>': return '.';
    case '?': return 0x61F;   // ؟
    default: return c;        // digits row, - = \ | ! @ # $ % ^ & * _ + : stay
    }
}

// Nigerian Yoruba (xkb ng yoruba): US QWERTY with ẹ Ẹ on Q, ọ Ọ on X, ṣ Ṣ on V (the letters q x v are not Yoruba).
uint32_t NigerianYoruba(unsigned char c) {
    switch (c) {
    case 'q': case 'Q': return 0x1EB8;
    case 'x': case 'X': return 0x1ECC;
    case 'v': case 'V': return 0x1E62;
    default: return c;
    }
}

// Turkish Q layout (tr-TR): dotless i on the I key, dotted i right of s-cedilla, g-breve / u-umlaut right of P, o-umlaut / c-cedilla on , and .
// The dotted i key gives U+0130 (dotted capital I) at both levels (the caps print capitals; ASCII "i" would turn into "I"); the I key keeps its
// letter I (the caps say I too); KeyTypedFor types dotless i / dotted i there.
uint32_t Turkish(unsigned char c) {
    switch (c) {
    // unshifted level
    case '`': return '"';
    case '-': return '*';
    case '=': return '-';
    case '[': return 0x11F;  // g-breve
    case ']': return 0xFC;   // u-umlaut
    case '\\': return ',';
    case ';': return 0x15F;  // s-cedilla
    case '\'': return 0x130; // dotted capital I (the key types i / I-dot)
    case ',': return 0xF6;   // o-umlaut
    case '.': return 0xE7;   // c-cedilla
    case '/': return '.';
    // shifted level
    case '~': return 0xE9;   // e-acute
    case '@': return '\'';
    case '#': return '^';
    case '$': return '+';
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return '_';
    case '{': return 0x11E;  // G-breve
    case '}': return 0xDC;   // U-umlaut
    case '|': return ';';
    case ':': return 0x15E;  // S-cedilla
    case '"': return 0x130;  // I-dot
    case '<': return 0xD6;   // O-umlaut
    case '>': return 0xC7;   // C-cedilla
    case '?': return ':';
    default: return c;
    }
}

// Georgian layout (QWERTY based, Mkhedruli; xkb `ge` / Windows Georgian): the letter keys carry the Georgian letter, seven of them add a
// second letter on the shifted level (W R T S J Z C); the other shifted letters and all digits / punctuation stay Latin.
uint32_t Georgian(unsigned char c) {
    switch (c) {
    case 'q': return 0x10E5; case 'w': return 0x10EC; case 'e': return 0x10D4; case 'r': return 0x10E0; case 't': return 0x10E2;
    case 'y': return 0x10E7; case 'u': return 0x10E3; case 'i': return 0x10D8; case 'o': return 0x10DD; case 'p': return 0x10DE;
    case 'a': return 0x10D0; case 's': return 0x10E1; case 'd': return 0x10D3; case 'f': return 0x10E4; case 'g': return 0x10D2;
    case 'h': return 0x10F0; case 'j': return 0x10EF; case 'k': return 0x10D9; case 'l': return 0x10DA;
    case 'z': return 0x10D6; case 'x': return 0x10EE; case 'c': return 0x10EA; case 'v': return 0x10D5; case 'b': return 0x10D1;
    case 'n': return 0x10DC; case 'm': return 0x10DB;
    // shifted level
    case 'W': return 0x10ED; case 'R': return 0x10E6; case 'T': return 0x10D7; case 'S': return 0x10E8;
    case 'J': return 0x10DF; case 'Z': return 0x10EB; case 'C': return 0x10E9;
    default: return c;
    }
}

// Russian layout (JCUKEN, GOST 14289): Cyrillic capitals as printed on the caps; letters are looked up by their lower-case US position
// (the caller lower-cases them). The shifted digit row differs at 2 3 4 6 7 (" № ; : ?), the shifted / key gives a comma.
uint32_t Russian(unsigned char c) {
    switch (c) {
    // letters and the keys that carry letters at either level
    case 'q': return 0x419; case 'w': return 0x426; case 'e': return 0x423; case 'r': return 0x41A; case 't': return 0x415;
    case 'y': return 0x41D; case 'u': return 0x413; case 'i': return 0x428; case 'o': return 0x429; case 'p': return 0x417;
    case '[': case '{': return 0x425;
    case ']': case '}': return 0x42A;
    case 'a': return 0x424; case 's': return 0x42B; case 'd': return 0x412; case 'f': return 0x410; case 'g': return 0x41F;
    case 'h': return 0x420; case 'j': return 0x41E; case 'k': return 0x41B; case 'l': return 0x414;
    case ';': case ':': return 0x416;
    case '\'': case '"': return 0x42D;
    case 'z': return 0x42F; case 'x': return 0x427; case 'c': return 0x421; case 'v': return 0x41C; case 'b': return 0x418;
    case 'n': return 0x422; case 'm': return 0x42C;
    case ',': case '<': return 0x411;
    case '.': case '>': return 0x42E;
    case '`': case '~': return 0x401;   // Ё
    // punctuation
    case '/': return '.';
    case '?': return ',';
    case '|': return '/';
    case '@': return '"';
    case '#': return 0x2116;            // №
    case '$': return ';';
    case '^': return ':';
    case '&': return '?';
    default: return c;                  // digits, - = \ and ! % * ( ) _ + stay
    }
}

// Korean 2-set (dubeolsik, KS X 5002): the letter keys carry Hangul compatibility jamo; Shift changes only Q W E R T O P (ㅃ ㅉ ㄸ ㄲ ㅆ ㅒ ㅖ).
// `c` is a lower-case letter (unshifted jamo) or an upper-case one (the shifted level); digits and signs are the US ones.
uint32_t Korean(unsigned char c) {
    static const uint16_t plain[26] = {   // a .. z
        0x3141, 0x3160, 0x314A, 0x3147, 0x3137, 0x3139, 0x314E, 0x3157, 0x3151, 0x3153, 0x314F, 0x3163, 0x3161,
        0x315C, 0x3150, 0x3154, 0x3142, 0x3131, 0x3134, 0x3145, 0x3155, 0x314D, 0x3148, 0x314C, 0x315B, 0x314B};
    if (c >= 'A' && c <= 'Z') {
        switch (c) {
        case 'Q': return 0x3143; case 'W': return 0x3149; case 'E': return 0x3138; case 'R': return 0x3132;
        case 'T': return 0x3146; case 'O': return 0x3152; case 'P': return 0x3156;
        default: return plain[c - 'A'];
        }
    }
    if (c >= 'a' && c <= 'z') return plain[c - 'a'];
    return c;
}
// Portuguese ISO layout (pt-PT): ç right of L, º ª right of ç, dead ~ ^ on the ISO key left of Enter, dead acute / grave right of + *.
uint32_t Portuguese(unsigned char c) {
    switch (c) {
    case '`': return '\\';
    case '-': return '\'';
    case '=': return 0xAB;   // «
    case '[': return '+';
    case ']': return 0xB4;   // ´ (dead key)
    case '\\': return '~';  // dead key
    case ';': return 0xE7;   // ç
    case '\'': return 0xBA;  // º
    case '/': return '-';
    case '~': return '|';
    case '@': return '"';
    case '^': return '&';
    case '&': return '/';
    case '*': return '(';
    case '(': return ')';
    case ')': return '=';
    case '_': return '?';
    case '+': return 0xBB;   // »
    case '{': return '*';
    case '}': return '`';    // dead key
    case '|': return '^';    // dead key
    case ':': return 0xC7;   // Ç
    case '"': return 0xAA;   // ª
    case '<': return ';';
    case '>': return ':';
    case '?': return '_';
    default: return c;       // digits (# $ %), letters, comma and full stop stay
    }
}

// Brazilian ABNT2 layout (pt-BR): ´ ` dead keys right of P, [ ] { } on the next keys, ç right of L, ~ ^ dead keys, ; : on the US "/" key
// (the extra ABNT key right of it carries / ?, and the ISO key left of Z carries \ |: neither has a US position, cosmetic only).
uint32_t Brazilian(unsigned char c) {
    switch (c) {
    case '`': return '\'';
    case '[': return 0xB4;   // ´ (dead key)
    case ']': return '[';
    case '\\': return ']';
    case ';': return 0xE7;   // ç
    case '\'': return '~';   // dead key
    case '/': return ';';
    case '~': return '"';
    case '^': return 0xA8;   // ¨ (dead key)
    case '{': return '`';    // dead key
    case '}': return '{';
    case '|': return '}';
    case ':': return 0xC7;   // Ç
    case '"': return '^';    // dead key
    case '?': return ':';
    default: return c;       // = + - _ digits, letters, comma, full stop and < > stay
    }
}
// Tamil InScript (X layout `in tam`, Windows "Tamil" KBDINTAM; the layout todi18n's Tamil is typed on): the Tamil letter (a code point) on
// the key at the position of each US character. Lower-case ASCII (and the unshifted symbols) name the plain level, upper-case ASCII (and the
// shifted symbols) the shifted level; a key with a single level gives it on both. Positions the layout leaves empty give 0 (a blank cap).
uint32_t TamilInScript(unsigned char c) {
    static const char kPlain[]   = "`1234567890-=qwertyuiop[]\\asdfghjkl;'zxcvbnm,./";
    static const char kShifted[] = "~!@#$%^&*()_+QWERTYUIOP{}|ASDFGHJKL:\"ZXCVBNM<>?";
    // plain level, shifted level per position, in the order of the strings above (0 = same as plain, kNone = nothing on the key)
    struct Level { uint32_t plain, shifted; };
    constexpr uint32_t kNone = 0xFFFFFFFFu;
    static const Level kLevels[] = {
        {0xBCA, 0xB92}, {'1', 0}, {'2', 0}, {'3', 0}, {'4', 0x20B9}, {'5', 0}, {'6', 0}, {'7', 0}, {'8', 0}, {'9', '('}, {'0', ')'}, {'-', 0xB83}, {'=', '+'},
        {0xBCC, 0xB94}, {0xBC8, 0xB90}, {0xBBE, 0xB86}, {0xBC0, 0xB88}, {0xBC2, 0xB8A}, {kNone, 0}, {0xBB9, 0xB99}, {kNone, 0}, {kNone, 0}, {0xB9C, 0}, {kNone, 0}, {0xB9E, 0}, {'\\', '|'},
        {0xBCB, 0xB93}, {0xBC7, 0xB8F}, {0xBCD, 0xB85}, {0xBBF, 0xB87}, {0xBC1, 0xB89}, {0xBAA, 0}, {0xBB0, 0xBB1}, {0xB95, 0}, {0xBA4, 0}, {0xB9A, 0}, {0xB9F, 0},
        {0xBC6, 0xB8E}, {0xB82, 0}, {0xBAE, 0xBA3}, {0xBA8, 0xBA9}, {0xBB5, 0xBB4}, {0xBB2, 0xBB3}, {0xBB8, 0xBB6}, {',', 0xBB7}, {'.', 0x964}, {0xBAF, '?'},
    };
    constexpr int kCount = int(sizeof(kLevels) / sizeof(kLevels[0]));
    bool shift = false;
    const char* at = nullptr;
    if (c >= 'A' && c <= 'Z') { shift = true; c = (unsigned char)(c + 32); }
    if (const char* p = c ? std::strchr(kPlain, c) : nullptr) at = p;
    else if (const char* q = c ? std::strchr(kShifted, c) : nullptr) { at = kPlain + (q - kShifted); shift = true; }
    if (!at || at - kPlain >= kCount) return c;
    const Level& level = kLevels[at - kPlain];
    if (level.plain == kNone) return 0;
    return shift && level.shifted ? level.shifted : level.plain;
}

// Bengali InScript (X layout in(ben), Windows "Bengali (India)"): one key, one code point; the consonants sit right of the home row's
// vowel signs, the digits row carries the Bengali digits. Letters are looked up by their ASCII case (the lower-case US letter is the
// unshifted level, the upper-case one the shifted level); the digit keys have no shifted level (the OS gives the digit again) except 9 and 0.
uint32_t Bengali(unsigned char c) {
    switch (c) {
    // digits row: ১ ... ৮ ৯ ০ - ঋ, shifted level repeats the digit (xkb has none) except ( ) ঃ ৃ
    case '1': case '!': return 0x09E7;
    case '2': case '@': return 0x09E8;
    case '3': case '#': return 0x09E9;
    case '4': case '$': return 0x09EA;
    case '5': case '%': return 0x09EB;
    case '6': case '^': return 0x09EC;
    case '7': case '&': return 0x09ED;
    case '8': case '*': return 0x09EE;
    case '9': return 0x09EF;
    case '0': return 0x09E6;
    case '=': return 0x098B;  // ঋ
    case '_': return 0x0983;  // ঃ
    case '+': return 0x09C3;  // ৃ
    // top row
    case 'q': return 0x09CC; case 'Q': return 0x0994;
    case 'w': return 0x09C8; case 'W': return 0x0990;
    case 'e': return 0x09BE; case 'E': return 0x0986;
    case 'r': return 0x09C0; case 'R': return 0x0988;
    case 't': return 0x09C2; case 'T': return 0x098A;
    case 'y': return 0x09AC; case 'Y': return 0x09AD;
    case 'u': return 0x09B9; case 'U': return 0x0999;
    case 'i': return 0x0997; case 'I': return 0x0998;
    case 'o': return 0x09A6; case 'O': return 0x09A7;
    case 'p': return 0x099C; case 'P': return 0x099D;
    case '[': return 0x09A1; case '{': return 0x09A2;
    case ']': return 0x09BC; case '}': return 0x099E;
    // home row
    case 'a': return 0x09CB; case 'A': return 0x0993;
    case 's': return 0x09C7; case 'S': return 0x098F;
    case 'd': return 0x09CD; case 'D': return 0x0985;
    case 'f': return 0x09BF; case 'F': return 0x0987;
    case 'g': return 0x09C1; case 'G': return 0x0989;
    case 'h': return 0x09AA; case 'H': return 0x09AB;
    case 'j': return 0x09B0; case 'J': return 0x09DD;
    case 'k': return 0x0995; case 'K': return 0x0996;
    case 'l': return 0x09A4; case 'L': return 0x09A5;
    case ';': return 0x099A; case ':': return 0x099B;
    case '\'': return 0x099F; case '"': return 0x09A0;
    // bottom row (z stays a Latin z on the OS layout)
    case 'x': return 0x0982; case 'X': return 0x0981;
    case 'c': return 0x09AE; case 'C': return 0x09A3;
    case 'v': return 0x09A8; case 'V': return 0x09A8;
    case 'b': return 0x09AC; case 'B': return 0x09AC;
    case 'n': return 0x09B2; case 'N': return 0x09B2;
    case 'm': return 0x09B8; case 'M': return 0x09B6;
    case '<': return 0x09B7;
    case '>': return 0x0964;  // ।
    case '/': return 0x09DF;  // য়
    case '?': return 0x09AF;  // য
    default: return c;        // ` ~ - \ | z Z , . stay
    }
}

// Pakistani Urdu keyboard (Windows "Urdu" / xkb pk urd-phonetic), shared by Urdu and Western Punjabi (Shahmukhi): the letter at the position of each
// US letter (upper case too: the lessons name letter keys by their capital). UrduShifted gives the Shift level of a letter key, 0 for the keys that carry only a
// combining mark (zabar, zer, pesh ...).
// Digits and the bracket keys keep their US characters (the mirrored brackets of the RTL keyboard are not drawn mirrored).
uint32_t Urdu(unsigned char c) {
    if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
    switch (c) {
    case 'q': return 0x642; case 'w': return 0x648; case 'e': return 0x639; case 'r': return 0x631; case 't': return 0x62A;
    case 'y': return 0x6D2; case 'u': return 0x621; case 'i': return 0x6CC; case 'o': return 0x6C1; case 'p': return 0x67E;
    case 'a': return 0x627; case 's': return 0x633; case 'd': return 0x62F; case 'f': return 0x641; case 'g': return 0x6AF;
    case 'h': return 0x62D; case 'j': return 0x62C; case 'k': return 0x6A9; case 'l': return 0x644;
    case 'z': return 0x632; case 'x': return 0x634; case 'c': return 0x686; case 'v': return 0x637; case 'b': return 0x628;
    case 'n': return 0x646; case 'm': return 0x645;
    case ';': return 0x61B; case ',': return 0x60C; case '.': return 0x6D4;     // ؛ ، ۔
    case ':': return ':'; case '<': return '<'; case '>': return '>';
    case '?': return 0x61F;                                                        // ؟
    default: return c;
    }
}
uint32_t UrduShifted(unsigned char lower) {
    switch (lower - 32) {
    case 'W': return 0x624; case 'R': return 0x691; case 'T': return 0x679; case 'U': return 0x626; case 'O': return 0x6C3;
    case 'A': return 0x622; case 'S': return 0x635; case 'D': return 0x688; case 'G': return 0x63A; case 'H': return 0x6BE;
    case 'J': return 0x636; case 'K': return 0x62E; case 'Z': return 0x630; case 'X': return 0x698; case 'C': return 0x62B;
    case 'V': return 0x638; case 'N': return 0x6BA;
    default: return 0;
    }
}
}  // namespace

KeyLayout KeyLayoutForLanguage(std::string_view languageCode) {
    return languageCode == "ta" ? KeyLayout::TAMIL : languageCode == "de" ? KeyLayout::DE : languageCode == "fr" ? KeyLayout::FR : languageCode == "it" ? KeyLayout::IT : languageCode == "es" ? KeyLayout::ES : languageCode == "es-MX" ? KeyLayout::LATAM :  (languageCode == "ar" || languageCode == "arz" || languageCode == "apc") ? KeyLayout::AR : languageCode == "ka" ? KeyLayout::GE : languageCode == "yo" ? KeyLayout::NG_YORUBA : languageCode == "ja" ? KeyLayout::JIS : languageCode == "ro" ? KeyLayout::RO : languageCode == "tr" ? KeyLayout::TR : languageCode == "fa" ? KeyLayout::FA : languageCode == "ru" ? KeyLayout::RU: languageCode == "te" ? KeyLayout::TE_INSCRIPT : languageCode == "ko" ? KeyLayout::KO  : languageCode == "pt" ? KeyLayout::PT : languageCode == "pt-BR" ? KeyLayout::PTBR : (languageCode == "hi" || languageCode == "mr") ? KeyLayout::DEVA : languageCode == "bn" ? KeyLayout::BN: (languageCode == "ur" || languageCode == "pa") ? KeyLayout::URDU : KeyLayout::US;
}

uint32_t KeyScriptCodepointFor(std::string_view languageCode, unsigned char usChar) {
    return languageCode == "jv" ? JavaneseScript(usChar) : 0;
}

bool KeyLayoutIsScript(KeyLayout layout) {
    switch (layout) {
    case KeyLayout::RU: case KeyLayout::KO: case KeyLayout::GE: case KeyLayout::FA: case KeyLayout::AR: case KeyLayout::URDU: case KeyLayout::TE_INSCRIPT:
    case KeyLayout::TAMIL: case KeyLayout::DEVA: case KeyLayout::BN: return true;
    default: return false;
    }
}

bool KeyLayoutHasIsoKey(KeyLayout layout) {
    switch (layout) {
    case KeyLayout::US: case KeyLayout::AR: case KeyLayout::TE_INSCRIPT: case KeyLayout::BN: case KeyLayout::DEVA: case KeyLayout::URDU:
    case KeyLayout::FA: case KeyLayout::JIS: case KeyLayout::TAMIL: case KeyLayout::KO: case KeyLayout::NG_YORUBA: return false;
    default: return true;
    }
}

uint32_t KeyLabelFor(KeyLayout layout, unsigned char usChar) {
    if (usChar == kIsoKeyChar) return !KeyLayoutHasIsoKey(layout) ? usChar : layout == KeyLayout::PTBR ? uint32_t('\\') : uint32_t('<');
    uint32_t label = usChar;
    if (layout == KeyLayout::DE) label = German(usChar);
    else if (layout == KeyLayout::IT) label = Italian(usChar);
    else if (layout == KeyLayout::ES) label = Spanish(usChar);
    else if (layout == KeyLayout::LATAM) label = LatinAmerican(usChar);
    else if (layout == KeyLayout::AR) return Arabic(usChar >= 'A' && usChar <= 'Z' ? (unsigned char)(usChar + 32) : usChar);  // the position's letter whatever the case
    else if (layout == KeyLayout::URDU) return Urdu(usChar);  // Arabic letters; no upper-casing
    else if (layout == KeyLayout::DEVA) label = Devanagari(usChar);
    else if (layout == KeyLayout::TE_INSCRIPT) return TeluguInScript(usChar >= 'A' && usChar <= 'Z' ? (unsigned char)(usChar + 32) : usChar);  // an upper-case letter names the position, as in the other layouts
    else if (layout == KeyLayout::TAMIL) return TamilInScript(usChar);
    else if (layout == KeyLayout::BN) label = Bengali(usChar >= 'A' && usChar <= 'Z' ? (unsigned char)(usChar + 32) : usChar);  // an upper-case letter names the key (lessons), not its shifted level
    else if (layout == KeyLayout::FA) return Persian(usChar);
    else if (layout == KeyLayout::KO) label = Korean(usChar);
    else if (layout == KeyLayout::RO) label = Romanian(usChar);
    else if (layout == KeyLayout::RU) label = Russian((unsigned char)(usChar >= 'A' && usChar <= 'Z' ? usChar + 32 : usChar));
    else if (layout == KeyLayout::JIS) label = Jis(usChar);
    else if (layout == KeyLayout::PT) label = Portuguese(usChar);
    else if (layout == KeyLayout::PTBR) label = Brazilian(usChar);
    else if (layout == KeyLayout::GE) label = Georgian(usChar);
    else if (layout == KeyLayout::NG_YORUBA) label = NigerianYoruba(usChar);
    else if (layout == KeyLayout::TR) label = Turkish(usChar);
    else if (layout == KeyLayout::FR) {
        // an upper-case letter names the position of its lower-case letter (the M position is "," whatever the level)
        label = usChar >= 'A' && usChar <= 'Z' ? French((unsigned char)(usChar + 32)) : French(usChar);
        if (usChar >= 'A' && usChar <= 'Z' && label >= 'a' && label <= 'z') label -= 32;
    }
    if (label >= 'a' && label <= 'z') label -= 'a' - 'A';  // ASCII letters as on the caps; ä ö ü keep their case: the shifted level is Ä Ö Ü
    return label;
}

uint32_t KeyTypedFor(KeyLayout layout, unsigned char usPlain, unsigned char usShifted, bool shift) {
    if (!usPlain) return 0;
    if (layout == KeyLayout::US) return shift ? usShifted : usPlain;
    if (layout == KeyLayout::AR) {  // no case: Shift is the other level
        if (shift && usPlain >= 'a' && usPlain <= 'z') return ArabicShifted(usPlain);
        return KeyLabelFor(layout, shift ? usShifted : usPlain);
    }
    if (layout == KeyLayout::BN) {  // two levels of its own on every key: Shift picks the shifted one (z stays a Latin letter)
        // the scancode table gives a letter position's shifted character in lower case too: Shift means the upper-case letter
        return Bengali(!shift ? usPlain : (usPlain >= 'a' && usPlain <= 'z') ? (unsigned char)(usPlain - 'a' + 'A') : usShifted);
    }
    if (layout == KeyLayout::URDU) {
        // only Arabic-script characters are typed: the other keys (digits, brackets, mark-only shifted keys) give 0, as a digit typed as an
        // ASCII cell would be taken for a letter of the language (cells 1-9 are letters)
        const bool letterPosition2 = usPlain >= 'a' && usPlain <= 'z';
        const uint32_t cp = letterPosition2 ? (shift ? UrduShifted(usPlain) : Urdu(usPlain)) : Urdu(shift ? usShifted : usPlain);
        return cp >= 0x600 ? cp : 0;
    }
    if (layout == KeyLayout::TE_INSCRIPT) {  // letter positions: Shift gives the other letter (TeluguInScript keys it by the upper-case letter)
        unsigned char c = shift ? usShifted : usPlain;
        if (shift && usPlain >= 'a' && usPlain <= 'z') c = (unsigned char)(usPlain - 32);  // the scancode table hands over the shifted letter in lower case too
        return TeluguInScript(c);
    }
    if (layout == KeyLayout::TAMIL) {  // Tamil letters have no case: the level alone decides (callers may hand over the shifted letter in lower case)
        unsigned char c = shift ? usShifted : usPlain;
        if (shift && c >= 'a' && c <= 'z') c = (unsigned char)(c - 32);
        return KeyLabelFor(layout, c);
    }
    if (layout == KeyLayout::JIS && shift && usPlain == '0') return 0;  // Shift-0 types nothing on a JIS keyboard
    if (layout == KeyLayout::NG_YORUBA && (usPlain == 'q' || usPlain == 'x' || usPlain == 'v')) {
        const uint32_t upper = NigerianYoruba(usPlain);
        return shift ? upper : upper + 1;  // ẹ ọ ṣ are the code point after their capitals
    }
    if (layout == KeyLayout::TR) {
        // i / I-dot: the I key types dotless i (I with Shift), the key right of s-cedilla types dotted i (I-dot with Shift)
        if (usPlain == 'i') return shift ? 'I' : 0x131;
        if (usPlain == '\'') return shift ? 0x130 : 'i';
    }
    const bool letterPosition = usPlain >= 'a' && usPlain <= 'z';
    if (layout == KeyLayout::DEVA) {  // no case: both levels are letters of their own
        if (shift && letterPosition) return DevanagariShiftedLetter(usPlain);
        return KeyLabelFor(layout, shift ? usShifted : usPlain);
    }
    if (layout == KeyLayout::KO && letterPosition) return Korean(shift ? (unsigned char)(usPlain - 32) : usPlain);  // jamo: Shift picks the double consonants
    if (layout == KeyLayout::GE && letterPosition) return KeyLabelFor(layout, shift ? (unsigned char)(usPlain - 32) : usPlain);  // the scancode table gives letters lower case even shifted; Georgian letters have no case, Latin ones keep Shift's
    if (layout == KeyLayout::FA) {
        if (letterPosition && shift) return PersianShiftedLetter(usPlain);
        const uint32_t typed = Persian(shift && !letterPosition ? usShifted : usPlain);
        return typed == 0x200D ? 0 : typed;
    }
    if (layout == KeyLayout::FR && usPlain == 'm' && shift) return '?';
    uint32_t label = KeyLabelFor(layout, letterPosition || !shift ? usPlain : usShifted);
    // KeyLabelFor gives ASCII letters upper case (as printed on the caps); typed, Shift decides
    if (label >= 'A' && label <= 'Z' && (letterPosition || !shift)) label = shift ? label : label + 32;
    // Cyrillic labels are capitals; typed without Shift they are lower case (Ё -> ё)
    if (!shift && ((label >= 0x410 && label <= 0x42F) || label == 0x401)) label += label == 0x401 ? 0x50 : 0x20;
    return label;
}

uint32_t KeyAltGrTypedFor(std::string_view languageCode, unsigned char usPlain, bool shift) {
    if (languageCode != "ha") return 0;
    switch (usPlain) {
    case 'b': return shift ? 0x181 : 0x253;    // Ɓ ɓ
    case 'd': return shift ? 0x18A : 0x257;    // Ɗ ɗ
    case 'k': return shift ? 0x198 : 0x199;    // Ƙ ƙ
    case 'y': return shift ? 0x1B3 : 0x1B4;    // Ƴ ƴ
    default: return 0;
    }
}

namespace {
// True when `upper` is the capital letter of `lower` (ASCII, Latin-1, Latin Extended-A pairs, Cyrillic, Turkish dotted/dotless i).
bool IsCapitalOf(uint32_t lower, uint32_t upper) {
    if (lower == 0x131) return upper == 'I';
    if (lower == 'i' && upper == 0x130) return true;
    if (lower >= 'a' && lower <= 'z') return upper == lower - 32;
    if (lower >= 0xE0 && lower <= 0xFE && lower != 0xF7) return upper == lower - 32;
    if (lower >= 0x100 && lower <= 0x17F) return upper == (lower & ~1u) && (lower & 1);
    if (lower >= 0x430 && lower <= 0x44F) return upper == lower - 32;
    if (lower >= 0x450 && lower <= 0x45F) return upper == lower - 80;
    if (lower >= 0x1E00 && lower <= 0x1EFF) return upper == (lower & ~1u) && (lower & 1);
    return false;
}
}  // namespace

uint32_t KeyShiftLabelFor(KeyLayout layout, unsigned char usPlain) {
    static const char kPlain[] = "`1234567890-=[]\\;',./";
    static const char kShifted[] = "~!@#$%^&*()_+{}|:\"<>?";
    unsigned char shifted = usPlain;
    if (usPlain >= 'a' && usPlain <= 'z') shifted = (unsigned char)(usPlain - 32);
    else for (int i = 0; kPlain[i]; ++i) if (kPlain[i] == char(usPlain)) shifted = (unsigned char)kShifted[i];
    const uint32_t up = KeyTypedFor(layout, usPlain, shifted, true), low = KeyTypedFor(layout, usPlain, shifted, false);
    if (!up || up == low || IsCapitalOf(low, up)) return 0;
    return up;
}

const char* KeyCapsNameFor(KeyLayout layout) {
    switch (layout) {
    case KeyLayout::DEVA: return "hi";
    case KeyLayout::TAMIL: return "ta";
    case KeyLayout::TE_INSCRIPT: return "te";
    case KeyLayout::BN: return "bn";
    case KeyLayout::AR: return "ar";
    case KeyLayout::FA: return "fa";
    case KeyLayout::URDU: return "ur";
    default: return "";
    }
}

bool KeyLabelDiffers(KeyLayout layout, unsigned char usChar) {
    return KeyLabelFor(layout, usChar) != KeyLabelFor(KeyLayout::US, usChar);
}

KeyLayout EditorKeyboardLayout(std::string_view languageCode) { return KeyLayoutForLanguage(languageCode); }

bool EditorTypesByPosition(std::string_view languageCode) {
    return !(languageCode == "zh" || languageCode == "yue" || languageCode == "wuu" || languageCode == "ja" || languageCode == "ko" || languageCode == "vi");
}

namespace {
// The character the key at `scanCode` types on the drawn keyboard of `languageCode`, also for the input-method languages (whose keys the
// editor otherwise leaves to the OS): the Configuration Mode hot keys are looked up by position on the keycaps the player sees.
uint32_t DrawnKeyCodepoint(std::string_view languageCode, uint16_t scanCode, bool shift, bool altGr) {
    if (scanCode >= 84 && scanCode <= 99) return 0;
    const KeyLayout layout = KeyLayoutForLanguage(languageCode);
    if (scanCode == 100) {  // the ISO key left of Z
        if (!KeyLayoutHasIsoKey(layout) || altGr) return 0;
        return shift ? (layout == KeyLayout::PTBR ? uint32_t('|') : uint32_t('>')) : KeyLabelFor(layout, kIsoKeyChar);
    }
    const unsigned char plain = (unsigned char)TypingKeyCharacter(scanCode, false, TypingKeyboard::US);
    const unsigned char shifted = (unsigned char)TypingKeyCharacter(scanCode, true, TypingKeyboard::US);
    if (plain <= ' ' || plain >= 0x7F) return 0;  // Space, Tab, Enter ... are not character keys here
    if (altGr) return KeyAltGrTypedFor(languageCode, plain, shift);
    if (const uint32_t script = KeyScriptCodepointFor(languageCode, shift ? shifted : plain)) return script;
    // the scancode table gives a letter key's shifted character in lower case too: Shift on a letter key is the upper-case letter
    const unsigned char shiftedTyped = plain >= 'a' && plain <= 'z' ? (unsigned char)(plain - 32) : shifted;
    const uint32_t cp = KeyTypedFor(layout, plain, shiftedTyped, shift);
    return cp > ' ' ? cp : 0;
}
}  // namespace

uint32_t EditorKeyCodepoint(std::string_view languageCode, uint16_t scanCode, bool shift, bool altGr) {
    if (!EditorTypesByPosition(languageCode)) return 0;
    return DrawnKeyCodepoint(languageCode, scanCode, shift, altGr);
}

uint32_t EditorHotKeyPress(std::string_view languageCode, uint16_t scanCode, uint32_t deleteKey, uint32_t resetKey) {
    for (const bool shift : {false, true}) {
        const uint32_t cp = EditorHotKeyFold(DrawnKeyCodepoint(languageCode, scanCode, shift, false));
        if (!cp) continue;
        if (cp == EditorHotKeyFold(deleteKey)) return deleteKey;
        if (cp == EditorHotKeyFold(resetKey)) return resetKey;
    }
    return 0;
}

bool EditorKeyIsDead(std::string_view languageCode, uint32_t cp) {
    const KeyLayout layout = KeyLayoutForLanguage(languageCode);
    if (layout == KeyLayout::US || layout == KeyLayout::JIS) return false;
    if (cp == 0xB4 || cp == 0xA8) return true;
    const bool deadAscii = layout == KeyLayout::DE || layout == KeyLayout::FR || layout == KeyLayout::ES || layout == KeyLayout::LATAM ||
                           layout == KeyLayout::PT || layout == KeyLayout::PTBR;
    return deadAscii && (cp == '^' || cp == '`' || cp == '~');
}

const std::vector<KeyLayoutInfo>& KeyLayoutInfos() {
    static const std::vector<KeyLayoutInfo> infos = {
        {KeyLayout::US, "us", "English (US, QWERTY)"},
        {KeyLayout::DE, "de", "German (QWERTZ)"},
        {KeyLayout::FR, "fr", "French (AZERTY)"},
        {KeyLayout::IT, "it", "Italian"},
        {KeyLayout::ES, "es", "Spanish (Spain)"},
        {KeyLayout::LATAM, "latam", "Spanish (Latin American)"},
        {KeyLayout::PT, "pt", "Portuguese (Portugal)"},
        {KeyLayout::PTBR, "br", "Portuguese (Brazil, ABNT2)"},
        {KeyLayout::RO, "ro", "Romanian (Standard)"},
        {KeyLayout::TR, "tr", "Turkish (Q)"},
        {KeyLayout::RU, "ru", "Russian (JCUKEN)"},
        {KeyLayout::GE, "ge", "Georgian"},
        {KeyLayout::AR, "ara", "Arabic (101)"},
        {KeyLayout::FA, "ir", "Persian (ISIRI 9147)"},
        {KeyLayout::URDU, "pk", "Urdu"},
        {KeyLayout::DEVA, "in", "Hindi / Marathi (Devanagari InScript)"},
        {KeyLayout::BN, "in-ben", "Bengali (InScript)"},
        {KeyLayout::TE_INSCRIPT, "in-tel", "Telugu (InScript)"},
        {KeyLayout::TAMIL, "in-tam", "Tamil (InScript)"},
        {KeyLayout::JIS, "jp", "Japanese (JIS)"},
        {KeyLayout::KO, "kr", "Korean (2-set Hangul)"},
        {KeyLayout::NG_YORUBA, "ng", "Yoruba (Nigeria)"},
    };
    return infos;
}

const char* KeyLayoutCode(KeyLayout layout) {
    for (const auto& i : KeyLayoutInfos())
        if (i.layout == layout) return i.code;
    return "us";
}

bool KeyLayoutFromCode(std::string_view code, KeyLayout* layout) {
    for (const auto& i : KeyLayoutInfos())
        if (code == i.code) { *layout = i.layout; return true; }
    return false;
}

KeyForm KeyLayoutForm(KeyLayout layout) {
    return layout == KeyLayout::JIS ? KeyForm::JIS : KeyLayoutHasIsoKey(layout) ? KeyForm::ISO : KeyForm::ANSI;
}

const char* KeyFormName(KeyForm form) { return form == KeyForm::JIS ? "JIS" : form == KeyForm::ISO ? "ISO" : "ANSI"; }

}  // namespace game

namespace game {
char KeyAltGrAsciiFor(KeyLayout layout, uint16_t scan, bool shift) {
    struct Row { KeyLayout layout; uint16_t scan; char altGr, shiftAltGr; };
    static const Row rows[] = {
#include "key_altgr.inc"
    };
    for (const Row& r : rows)
        if (r.layout == layout && r.scan == scan) return shift ? r.shiftAltGr : r.altGr;
    return 0;
}
}  // namespace game
