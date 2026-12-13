#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace game {

// Physical keyboard layouts the TOD tutorial can draw. The lessons themselves stay in US key positions (as the original,
// whose tables are indexed by the US character of a key position): a lesson asks for the US character "[", and on a German
// keyboard the key in that position is labelled "Ü". Typed keys are read by position too (play.cpp), so the labels and the
// lesson agree whatever the OS layout is, and AltGr is never needed.
enum class KeyLayout { US = 0, DE = 1, FR = 2, IT = 3, ES = 4, LATAM = 5, NG_YORUBA = 6, JIS = 16, RO = 40, RU = 60, TR = 41, FA = 31, GE = 70, KO = 90 , PT = 50, PTBR = 51, TE_INSCRIPT = 35, DEVA = 30, BN = 20, AR = 21, URDU = 7, TAMIL = 36 };  // FR: AZERTY (fr-FR); IT: Italian QWERTY (it-IT); ES: Spanish ISO (es-ES); LATAM: Latin American (es-MX); GE: Georgian (ka); TE_INSCRIPT: Telugu InScript (te; X layout in(tel)), labels are Telugu code points drawn from lang/te.keycaps; JIS: Japanese JIS keyboard, Latin labels (ja); NG_YORUBA: US with ẹ ọ ṣ on Q X V (xkb ng yoruba); RO: Romanian Standard (SR 13392); RU: Russian JCUKEN (ru-RU, Cyrillic labels); TR: Turkish Q (tr-TR); DEVA: Devanagari InScript (hi, mr); FA: Persian (ISIRI 9147 / Windows "Persian", fa-IR) // PT: Portuguese ISO (pt-PT); PTBR: Brazilian ABNT2 (pt-BR)

// KO: Korean 2-set (dubeolsik), Hangul compatibility jamo (U+3131..) on the letter keys, everything else as US.
// The keyboard layout that goes with an in-game language code ("" / "en": US, "de": DE, "fr": FR, "it": IT, "es": ES, "es-MX": LATAM, "ru": RU, "ro": RO, "ko": KO, "te": TE_INSCRIPT, "ta": TAMIL). Languages without a drawn
// layout yet give US. Used when the layout is tied to the language (TOD_KEY_LAYOUT=language) instead of the attached keyboard.
KeyLayout KeyLayoutForLanguage(std::string_view languageCode);
// True for the layouts whose caps carry another script (Cyrillic, Hangul, Arabic, Indic, Georgian ...): the tutorial's laptop shows these when the in-game
// language is written that way, whatever the system's keyboard layout is. The Latin-script layouts follow the system layout instead.
bool KeyLayoutIsScript(KeyLayout layout);

// Languages written in their own script whose usual input method is a script layout on the US QWERTY keyboard (jv: X `id javanese`):
// the code point the key at the position of the US character `usChar` types in that layout, 0 if the language has none or the key
// types the Latin character. The caps stay US (KeyLayoutForLanguage gives US); only the Drill input (TOD_KEY_LAYOUT=language) uses this.
uint32_t KeyScriptCodepointFor(std::string_view languageCode, unsigned char usChar);

// The layouts a user can pick in Options > Keyboard setup (every layout the tutorial laptop can draw), with their short code (xkb style: "de",
// "latam", "in-tel") and spelled-out name. KeyLayoutFromCode: false for an unknown code (the setting then counts as automatic).
struct KeyLayoutInfo { KeyLayout layout; const char* code; const char* name; };
const std::vector<KeyLayoutInfo>& KeyLayoutInfos();
const char* KeyLayoutCode(KeyLayout layout);
bool KeyLayoutFromCode(std::string_view code, KeyLayout* layout);
// The physical form of keyboard a layout is printed for: ANSI (no extra key left of Z), ISO (the extra key) or JIS. A layout chosen on a keyboard
// of another form has keys that do not exist or move: the setup screen warns about it. KeyLayoutFormName: "ANSI" / "ISO" / "JIS".
enum class KeyForm { ANSI, ISO, JIS };
KeyForm KeyLayoutForm(KeyLayout layout);
const char* KeyFormName(KeyForm form);

// The label (a code point) that the key at the position of the US character `usChar` carries in `layout`, for the unshifted
// and the shifted level; US characters are what the lesson tables hold, so a shifted US character gives the shifted label.
// ASCII letters come back upper case ("Z", as printed on the caps); ä ö ü keep their case (unshifted ä, shifted Ä).
uint32_t KeyLabelFor(KeyLayout layout, unsigned char usChar);
// The character (code point) the key at the position of the US characters `usPlain` / `usShifted` (what the US layout types there
// without and with Shift) types in `layout`, with Shift or without: letters in the case Shift asks for, 0 if the key types nothing
// there. A layout-true counterpart of the OS layout, for tests that must not depend on the attached keyboard.
uint32_t KeyTypedFor(KeyLayout layout, unsigned char usPlain, unsigned char usShifted, bool shift);
// Characters typed with AltGr (right Alt) in the language's tutorial/Drill keyboard, on the position of the US character `usPlain`
// (letter): Hausa hook letters ɓ ɗ ƙ ƴ on b d k y (their capitals with Shift). 0 when AltGr does nothing there.
// The ASCII character the key with USB scancode `scan` types on `layout` with AltGr held (with Shift too when `shift`): @ # \\ { } [ ] | ~ ^ ` where
// the layout keeps them on that level (src/game/key_altgr.inc, tools/make_key_altgr.py); 0 when there is none.
char KeyAltGrAsciiFor(KeyLayout layout, uint16_t scan, bool shift);
uint32_t KeyAltGrTypedFor(std::string_view languageCode, unsigned char usPlain, bool shift);
// The shifted level of the key at the position of the US character `usPlain` (a code point), to be printed small next to the main
// label of the cap; 0 when the key has no second label worth drawing: nothing typed, or just the capital of the main letter.
uint32_t KeyShiftLabelFor(KeyLayout layout, unsigned char usPlain);
// Name of the bitmap label set (lang/NAME.keycaps, tools/make_keycaps.py) that draws the labels of `layout` the stroke font cannot
// ("hi" for Hindi and Marathi, "ar" for ar/arz/apc, "ur" for ur/pa ...: languages sharing a layout share the file), "" for the
// layouts drawn entirely by the stroke font.
const char* KeyCapsNameFor(KeyLayout layout);
// The extra key of ISO keyboards between the left Shift and Z ("<" ">" on de/fr/it/es ..., "\\" "|" on ABNT2) has no US position. The tutorial
// calls it by the stand-in character kIsoKeyChar (not a printable one): KeyLabelFor(layout, kIsoKeyChar) is its label, the physical key
// (HID usage 100) types it, and it belongs to the left pinky. KeyLayoutHasIsoKey: the layout's laptop is drawn with that key.
constexpr unsigned char kIsoKeyChar = 0x7F;
bool KeyLayoutHasIsoKey(KeyLayout layout);
// True when KeyLabelFor differs from the US character (upper-cased for letters), i.e. the US art is wrong for the key.
bool KeyLabelDiffers(KeyLayout layout, unsigned char usChar);

// Configuration Mode's editor (the laptop scene) draws the keyboard of the language being edited and reads the keys by position, so the
// character a key types is the one its keycap shows, whatever the OS layout is. EditorKeyboardLayout: the layout drawn for a language
// (= KeyLayoutForLanguage). EditorTypesByPosition: false for the languages written through an input method (zh yue wuu ja ko vi): there the
// OS text events stay the input. EditorKeyCodepoint: the code point the physical key `scanCode` (USB usage, as Platform events carry it) types
// for `languageCode` with Shift / AltGr, 0 when the editor must take the OS text instead (numpad, non-character keys, input-method
// languages, AltGr levels the language does not define, the ISO key on a layout without it). A dead key's accent comes back as the accent.
KeyLayout EditorKeyboardLayout(std::string_view languageCode);
bool EditorTypesByPosition(std::string_view languageCode);
uint32_t EditorKeyCodepoint(std::string_view languageCode, uint16_t scanCode, bool shift, bool altGr);
// The entry view's hot keys (Delete, Reset; lang/*.lang `editor_delete` / `editor_reset`, default d / r) are letters of the language's drawn
// keyboard, found by position on both levels (so Shift, Caps and the OS layout do not matter), also for the input-method languages (there the
// keycaps are the Latin ones, jamo for ko, and the key is taken before the input method sees it). EditorHotKeyPress: deleteKey / resetKey when
// the physical key `scanCode` carries that letter (compared without case), else 0. EditorHotKeyFold / EditorHotKeyUpper: lower / upper case
// of the letters that have one (ASCII, Cyrillic); the key help draws the upper-case form.
uint32_t EditorHotKeyPress(std::string_view languageCode, uint16_t scanCode, uint32_t deleteKey, uint32_t resetKey);
inline uint32_t EditorHotKeyFold(uint32_t cp) {
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0x410 && cp <= 0x42F) return cp + 32;
    if (cp >= 0x400 && cp <= 0x40F) return cp + 80;
    return cp;
}
inline uint32_t EditorHotKeyUpper(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0x430 && cp <= 0x44F) return cp - 32;
    if (cp >= 0x450 && cp <= 0x45F) return cp - 80;
    return cp;
}
// True when EditorKeyCodepoint's result `cp` is a dead key's accent (waits for the next letter): the acute / diaeresis keys of the
// European layouts, and ^ ` ~ on the layouts that have them as dead keys (de fr es es-MX pt pt-BR); on the others (US ...) they are plain characters.
bool EditorKeyIsDead(std::string_view languageCode, uint32_t cp);

}  // namespace game
