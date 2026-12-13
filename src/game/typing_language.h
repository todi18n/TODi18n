#pragma once
// In-game language of the typing words (Options -> Language). A language is two runtime files made by
// tools/import_typing_language.py from a todi18n profile: LANG.bank (word banks) and LANG.lang (letters).
// Letters outside ASCII are stored in the words as the ASCII "cell" character they take over (todi18n's scheme).
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "game/typing_words.h"

namespace game {

struct TypingLetter {
    char32_t codepoint = 0;
    char cell = 0;               // the ASCII character this letter is stored as in the words
    char base = 0;               // ASCII letter whose model it is drawn from (0: see `like`)
    bool upper = false;
    char32_t partner = 0;        // other-case letter, accepted as the same key
    std::string ascii;           // lower-case ASCII spelling (ae for a-umlaut), typed when the keyboard has no such key
    std::vector<std::string> marks;  // diaeresis, acute ...: drawn over the base letter
};

// Languages whose letters cannot be models (Devanagari ...): rendered glyphs in an alpha atlas made by the importer.
struct TypingGlyphAtlas {
    struct Rect { uint16_t x, y, w, h; };
    int width = 0, height = 0;
    std::vector<uint8_t> alpha;       // width * height
    std::vector<Rect> rects;          // glyph id -> rectangle; every glyph box is `boxHeight` tall with the baseline at row `baseline`
    int baseline = 0, boxHeight = 0, fontSize = 0, pad = 0;
    bool rtl = false;                 // words run from the right edge of the poster to the left
    bool referenceOnly = false;       // only the yellow reference line uses glyphs (hanzi, kana, Vietnamese); the typed line stays Latin
    uint32_t serial = 0;              // changes whenever another language's atlas is loaded
    // Glyphs shaped at run time (words the player typed) are appended after the file's: ids >= baseCount, rows below baseHeight. The
    // renderer keeps the file's glyphs in the sheet and makes one small picture of its own for each appended glyph.
    int baseHeight = 0, baseCount = 0;
};
// One shaped glyph of a word and the index of the first character (cell) it covers.
struct TypingAkshara { int glyph, start, end; };  // end: first cell after it, -1: where the next one starts

// Run-time shaping of words the shipped atlas has no glyphs for (words the player typed in Configuration Mode). The platform layer
// installs a shaper; it renders `text` (UTF-32, one cluster) with the font into a `height`-tall alpha strip: the pen starts at x = pad,
// the baseline is row `baseline`, the strip is advance + 2 * pad + 8 wide. False if the font cannot be read.
struct TypingShapeJob { std::string fontPath, languageTag; std::u32string text; int size = 0, baseline = 0, height = 0, pad = 0; bool rtl = false; };
struct TypingShapeResult { int width = 0; std::vector<uint8_t> alpha; };  // width * job.height
using TypingShapeFn = bool (*)(const TypingShapeJob&, TypingShapeResult&);
void TypingLanguageSetShaper(TypingShapeFn shaper);

struct TypingLanguageInfo { std::string code, menu, name; };   // name: the language in its own script ("Deutsch")

// Languages found in `directory` (every LANG.lang with a LANG.bank), sorted by code. English is not listed.
// Single-language build: from now on only `code` is installed, selectable and loaded (English included: it is not offered, and any request
// for another language loads this one). Call once before anything else; "" lifts the restriction.
void TypingLanguageRestrict(std::string_view code);
bool TypingLanguageRestricted();
std::vector<TypingLanguageInfo> TypingLanguagesInstalled(const std::string& directory = "lang");
// "" or "en": the built-in English words. False (and English stays active) if the files are missing or invalid.
bool TypingLanguageSet(std::string_view code, const std::string& directory = "lang");
std::string_view TypingLanguageCode();
// Translated instructor voice: the WAV that replaces a bank sound ("TypingSound/voice/org/x.wav") in the active language, or "" (use the
// English one). Files live in LANG/voice/ (tools/voice_pack.py, docs/VOICE-TRANSLATION.md). The frames function gives its length at 60 Hz.
// The generated recordings live in the game data folder: GAME/voice/LANG/<path after "sound/voice/"> (set once at start-up; the older
// lang/LANG/voice/ is still searched as a fallback).
void TypingVoiceSetDirectory(const std::string& directory);
std::string TypingVoiceOverride(std::string_view soundPath);
int TypingVoiceOverrideFrames(const std::string& file);
// Reference-line languages (ja zh yue wuu): LANG.map ties Unicode code points to glyph ids of the atlas, so an editor can show and
// accept symbols. Glyph id in the active language's atlas for this character, or -1 (also for languages without a .map).
int TypingLanguageSymbolGlyph(char32_t cp);
// The code point of this glyph id of the active atlas; 0 if unknown.
char32_t TypingLanguageGlyphSymbol(int glyph);
// True if the active language has a symbol map (LANG.map).
bool TypingLanguageHasSymbolMap();
// True if the active language is typed in Telex (Vietnamese: the `.lang` line `telex 1`).
bool TypingLanguageTelex();
// Every character the active symbol map has a glyph for, in code point order (kana first, then hanzi): what the editor's symbol picker offers.
std::vector<char32_t> TypingLanguageSymbolList();
// Applies the `language=` line of the typing settings file (<save>.typing.ini); missing file or line: English.
void TypingLanguageLoadSetting(const std::string& settingsPath, const std::string& directory = "lang");
// The language's bank of this name, or an empty span (then the caller uses English).
std::span<const TypingWordRecord> TypingLanguageBank(std::string_view name);
// The directory the language files were last looked for in ("lang" by default).
const std::string& TypingLanguageDirectory();
// The language's own bank of this name as shipped, ignoring user edits (empty for built-in English).
std::span<const TypingWordRecord> TypingLanguageShippedBank(std::string_view name);
// True if the active language's bank of this name is a placeholder (`bank NAME COUNT placeholder`, tools/make_placeholder_banks.py): the game
// plays its words, but the pack has no translation; the editor treats it like a bank the pack does not ship.
bool TypingLanguageBankPlaceholder(std::string_view name);
// Names of the banks the active language ships (sorted; empty for built-in English).
std::vector<std::string> TypingLanguageShippedBankNames();

// User edits (typing_dictionary.h): a bank that replaces the language's own in TypingLanguageBank. Keyed by language code; the
// built-in English ("") is "en-GB", the same words. Survives language switches; texts are owned here.
struct TypingOverrideRecord { uint16_t measure = 0, flags = 0; std::string text; std::vector<TypingAkshara> spans; bool added = false; };   // added: the user added this entry (it is no edit of a shipped one)   // spans: the shaped / reference glyphs of this text
void TypingLanguageSetOverride(std::string_view code, std::string_view bank, const std::vector<TypingOverrideRecord>& records);
void TypingLanguageClearOverrides(std::string_view code);
// Removes the override of one bank (the bank is back to the pack's words, or to the English fallback); other banks are untouched.
void TypingLanguageClearOverride(std::string_view code, std::string_view bank);
// Changes whenever the active language or any override changes (for caches).
uint32_t TypingLanguageGeneration();
// The glyph spans the language pack itself has for this text (no user edits, no run-time shaping): reference languages' hanzi / kana.
std::span<const TypingAkshara> TypingLanguageShippedAksharas(std::string_view text);
std::vector<std::string> TypingLanguageOverrideBankNames(std::string_view code);
bool TypingLanguageHasOverride(std::string_view code, std::string_view bank);
// Per record of the ACTIVE language's override of `bank`: true if the user added it. Empty without an override.
std::vector<bool> TypingLanguageOverrideAdded(std::string_view bank);
// Called after every successful TypingLanguageSet with the new code ("" = English), so the editor's module can load the user's edits.
void TypingLanguageSetHook(void (*hook)(std::string_view code));

// The letter stored as this ASCII cell in the active language, or null.
const TypingLetter* TypingLanguageLetter(char cell);
// What a typed Unicode code point stands for in the words: the cell character, or 0 if the language has no such letter.
char TypingLanguageCell(char32_t codepoint);
// A dead key's spacing accent (^ ¨ ` ´ ~ ¸) as typed text: true if it is one.
bool TypingIsDeadAccent(char32_t accent);
// The precomposed letter for a dead-key accent followed by a base letter (0: none). SDL without an input method
// delivers the accent and the letter as two separate texts.
char32_t TypingComposeDeadKey(char32_t accent, char32_t base);
// The glyph atlas of the active language, or null (then letters are the models).
const TypingGlyphAtlas* TypingLanguageAtlas();
// Latin languages: glyphs of the extra letters as todi18n's font draws them (lang/LANG.cells), laid over the model text in place
// of the letter's models; null if the language has none. TypingLanguageCellGlyph then gives the glyph of such a cell.
const TypingGlyphAtlas* TypingLanguageOverlayAtlas();
// The atlas glyph of the letter stored as this cell, or -1.
int TypingLanguageCellGlyph(char cell);
// The shaped glyphs of this word (text in cell characters); empty if the language has none for it.
// Two records may share a text with different symbols (zh: same pinyin, other hanzi), so a record is found by where its text lives
// (`text` as a view of the record's own text finds it); copies of the text find the first record of that text.
std::span<const TypingAkshara> TypingLanguageAksharas(std::string_view text);
// The same for a copy of the text whose record is known: `record` is the record's text pointer (TypingWordRecord::text.data()), or null.
std::span<const TypingAkshara> TypingLanguageAksharas(std::string_view text, const char* record);
// The identity key of a record's text storage for the overload above. Only the address is used (compared, never read as a C string:
// a string_view's data() need not be null-terminated).
inline const char* TypingRecordKey(std::string_view recordText) { return recordText.data(); }
// The letter a Latin key types in this language (Korean 2-set on a US keyboard: q is the jamo B), as its cell; 0 if none.
char TypingLanguageKeyCell(char latin);
// The letters of the language's keyboard that stand for Delete and Reset in Configuration Mode's entry view (lang `editor_delete` /
// `editor_reset`, the first letters of the language's words for the actions); 'd' and 'r' for the languages that do not set them.
void TypingLanguageEditorKeys(char32_t& deleteKey, char32_t& resetKey);
// The glyph of every character of this word in the shape its neighbours give it (joined scripts), -1 for none; empty if the
// language has no such list for it (then the letter's own glyph is used).
std::span<const int> TypingLanguageForms(std::string_view text);
// The ASCII spelling of the letter stored as this cell (empty: none).
std::string_view TypingLanguageAscii(char cell);
// True while a language other than English is active.
bool TypingLanguageActive();
// True for an ASCII character that the active language uses as a cell (it must not be typed as itself).
bool TypingLanguageReserved(char c);
// Case-fold for comparing keys: ASCII lower case; an upper-case language letter folds to its lower-case cell.
char TypingLanguageFold(char c);

// Glyphs of the Configuration Mode screens (lang/ui.atlas + ui.map, made by tools/build_ui_atlas.py): Latin text in a narrow sans face,
// regular or bold; each glyph box is exactly its advance wide. Null if the files are missing. The glyph of a code point, or -1.
const TypingGlyphAtlas* TypingUiAtlas();
int TypingUiGlyph(char32_t codepoint, bool bold);
int TypingUiItalicGlyph(char32_t codepoint);  // bold italic sans (the speech bubble's text)
int TypingUiSerifGlyph(char32_t codepoint);   // bold serif face (the menu drum's label)

// Glyphs of the record name entries (lang/names.atlas + names.map, made by tools/build_name_atlas.py): one glyph per
// non-ASCII code point of any language, independent of the active language. Loaded on first use; null if the files are missing.
const TypingGlyphAtlas* TypingNameAtlas();
// The glyph of this code point in the name atlas, or -1.
int TypingNameGlyph(char32_t codepoint);
// Forget the loaded name glyphs (the next use loads them again from the directory of the last TypingLanguageSet).
void TypingNameReload();

} // namespace game
