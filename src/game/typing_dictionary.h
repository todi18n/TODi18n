#pragma once
// Word lists as files and as user edits (Configuration Mode). A Dictionary is the JSON form of a language's banks: real Unicode
// text instead of the game's cell codes (typing_language.h). The user's edits of a language live in one file next to the save
// (<prefix>.typing.lang-CODE.json, same schema as the shared files, only the changed banks) and are applied through
// TypingLanguageSetOverride, so TypingWords() sees them. Everything here works on the ACTIVE language (TypingLanguageSet).
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace game {

// A symbol shown over a stretch of the typed text (reference-line languages: kana / hanzi over romaji / pinyin).
struct DictSymbol { char32_t cp = 0; int start = 0, end = 0; };   // cells [start, end) of the text
struct DictRecord {
    int measure = -1, flags = -1;   // -1: absent in the file (computed / kept on import)
    std::string text;               // UTF-8 (an untranslated English entry: the English text itself, see `english`)
    std::vector<DictSymbol> symbols;   // empty: the shipped symbols of this text stay
    int added = -1;                 // 1: the user added this entry ("added": true in the file); 0 / -1: a shipped entry or not stated (old files)
    int english = -1;               // 1: "english": true - the text is the entry's untranslated English source (Latin letters as they are, whatever the language's letters are)
};
struct Dictionary {
    std::string language, languageName;   // lang/ code ("en-GB" for the built-in English) and its English name
    std::map<std::string, std::vector<DictRecord>> banks;
    // Banks of `banks` that are still the built-in English text because the language pack does not ship them ("fallback" in the file;
    // informational: the content decides, so a bank listed here whose text was changed is an edit, and an unlisted bank equal to the
    // English text is no edit either).
    std::vector<std::string> fallback;
};

constexpr size_t kDictionaryMaxFileBytes = 4 << 20;   // import cap (a full English export is 0.95 MB)
constexpr size_t kDictionaryMaxPoolEntries = 2000;    // growable banks
constexpr size_t kDictionaryMaxTextCells = 80;

// ---- JSON
std::string DictionaryToJson(const Dictionary& d);
// Strict parse + schema check (format, version 1, field types, roles; lang/todi18n-dictionary.schema.json is the same contract);
// no language rules. Quiz banks are {question, correct[8], wrong[]}, survey banks {question, answers[3] with weight 0..2}, all
// others lists; in memory they are flat record lists in the game's order (flags = the survey weight). False with messages in `problems`.
bool DictionaryFromJson(std::string_view json, Dictionary& out, std::vector<std::string>& problems);

// The first-letter rule of a quiz (the player picks a head by typing its answer's first letter): `answers` are the texts of
// records 1.. (the first 8 are the correct ones). Returns a message, or empty if the quiz can always be set up.
std::string DictionaryQuizProblem(const std::vector<std::string>& answers);

// ---- the active language's text <-> cells
// Cell text of a record -> Unicode (letters the language took over are mapped back). 
std::string DictionaryCellsToText(std::string_view cells);
// Unicode -> cell text; false with `problem` set if a character cannot be typed in the active language.
bool DictionaryTextToCells(std::string_view utf8, std::string& cells, std::string& problem);
// The `measure` of a record text (todi18n's per-character weights summed over the base letters).
int DictionaryMeasure(std::string_view cells);
// Banks of this name may gain and lose entries (word pools and built-in lists); all others keep count, order and flags.
bool DictionaryBankGrows(std::string_view bank);

// ---- the active language
// Everything (`onlyEdited` false) or only the banks with user edits.
Dictionary DictionaryExport(bool onlyEdited);
// Validates `d` (all or nothing) and, if it is fine, installs its banks as the user's edits in memory. Warnings (skipped banks)
// go to `problems` too; the return value says whether the edits were applied.
bool DictionaryApply(const Dictionary& d, bool allowOtherLanguage, std::vector<std::string>& problems);
// Back to the shipped words (one bank / all).
void DictionaryReset(std::string_view bank);
void DictionaryResetAll();

// ---- translation state
// Every bank the language pack does not ship is shown with the built-in English text ("fallback") until the user edits it; the
// edit is stored like any other (user file, override) and the game then uses it in place of the English words.
// True if the active language's pack ships this bank (built-in English and en-GB: all of them).
bool DictionaryShipped(std::string_view bank);
// True while the bank is the English fallback: not shipped by the pack and not edited (Reset brings it back).
bool DictionaryFallback(std::string_view bank);
// True if entry `index` of a bank the pack does not ship still is the English text (same letters, and no symbols of the user's).
// Entries of shipped banks are never untranslated: the pack's words count as translated, even where they equal the English word.
// An entry that legitimately equals the English text (a name, a number, a single key) cannot be told from an untranslated one.
bool DictionaryEntryUntranslated(std::string_view bank, size_t index);
// The English source of an untranslated entry as plain Latin text (the entry's cells as they are), or empty if the entry is translated.
// In a language whose letters replace the Latin ones (Hindi, Arabic, Korean ...) the cells of an English word show as that script's
// letters one by one, which nobody can read as English; the editor shows this text instead, so the translator knows what to translate.
std::string DictionaryEntryEnglish(std::string_view bank, size_t index);
// Translation progress of a bank: `translated` = shipped by the pack, or edited so that at least one entry differs from the English
// text; `entries` / `translatedEntries` count entries (a shipped bank: all of them translated).
struct DictProgress { int entries = 0, translatedEntries = 0; bool translated = true; };
DictProgress DictionaryBankProgress(std::string_view bank);
// Every bank name of the active language (all banks of the game), sorted.
std::vector<std::string> DictionaryAllBanks();

// ---- single edits (the editor)
// Replaces the text of entry `index` of a bank (Unicode); the measure keeps its offset from the rule, a pool stays sorted.
// Returns the entry's new index, or -1 with `problem` set. Does not write the file (DictionarySaveUser).
int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, std::string& problem);
// The same with new symbols (reference-line languages): `symbols` replace the entry's symbols; empty keeps / drops them as the text says.
int DictionaryEditEntry(std::string_view bank, size_t index, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem);
// Adds an entry to a bank that grows, at its sorted position; returns its index or -1.
int DictionaryAddEntry(std::string_view bank, std::string_view utf8, std::string& problem);
int DictionaryAddEntry(std::string_view bank, std::string_view utf8, const std::vector<DictSymbol>& symbols, std::string& problem);
// Another entry of a bank that grows (pool, built-in list) with the same letters and the same symbols as `utf8` + `symbols`, or -1;
// `ignore` is the entry being edited (-1: a new one). Such an entry is refused by the edits and by the import, with a message
// naming the entry. The same letters under other symbols (zh pinyin, two hanzi) are NOT a repeat: see DictionarySameReading.
int DictionaryRepeatOf(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols);
// Another entry with the same letters but other symbols (reference-line languages), or -1: allowed, the editor only tells.
int DictionarySameReading(std::string_view bank, int ignore, std::string_view utf8, const std::vector<DictSymbol>& symbols);
// True if the active language shows symbols over its words (reference line, with a code point map): the editor then asks for them.
bool DictionaryHasSymbols();
// Symbols the editor may use: true if the active language has a glyph for the code point.
bool DictionarySymbolAvailable(char32_t cp);
// Splits the cells [0, cellCount) over `symbols` (cp only is set; start / end are filled): kana by their romaji, otherwise evenly.
// `sure` tells whether every symbol could be placed from its reading (the editor shows the split for confirmation when not).
std::vector<DictSymbol> DictionarySplitSymbols(std::u32string_view symbols, std::string_view cells, bool& sure);
// Removes an entry that the user added (see DictionaryDeletable); returns false with `problem` set otherwise.
bool DictionaryDeleteEntry(std::string_view bank, size_t index, std::string& problem);
// True if the entry was added by the user (origin is tracked per record, so an edited shipped entry is never deletable). Files that
// do not state the origin (older exports) are read by the old rule: the bank has more entries than the shipped one and the text is
// not among the shipped words.
bool DictionaryDeletable(std::string_view bank, size_t index);
// The current text of an entry as Unicode, and its measure / flags.
bool DictionaryEntry(std::string_view bank, size_t index, DictRecord& out);
size_t DictionaryBankSize(std::string_view bank);
// True if the bank differs from the shipped words.
bool DictionaryEdited(std::string_view bank);

// ---- shared files
// todi18n-CODE.json for the active language (en-GB for the built-in English).
std::string DictionaryFileName();
// Writes the active language's complete dictionary (with the user's edits) to `path`.
bool DictionaryExportFile(const std::string& path, std::string& problem);
// Reads `path`, validates it for the active language and installs its banks as the user's edits (all or nothing), then saves the
// user's file. `problems` gets every message (errors and warnings); `banks` the number of banks that were installed.
bool DictionaryImportFile(const std::string& path, std::vector<std::string>& problems, int* banks);

// ---- the user's file
// Path prefix of the user's files (the save path); empty disables the files.
void DictionarySetUserPrefix(std::string prefix);
std::string DictionaryUserFile(std::string_view code);
// Writes the active language's edited banks (atomic: temp file + rename); with no edits the file is removed. False when the edits could not
// be written, including when no save path is set.
bool DictionarySaveUser();
// Reads the file of `code` into memory as edits; missing file is fine (true). Installed as the TypingLanguageSet hook.
// An unusable file (bad JSON, failed validation, over 4 MB) is moved to <file>.bad, the language runs on the shipped text, false is returned
// and DictionaryLoadProblem(code) says what happened (empty when the last file read for that language was fine).
bool DictionaryLoadUser(std::string_view code);
std::string DictionaryLoadProblem(std::string_view code);
void DictionaryInstallHook();

}  // namespace game
