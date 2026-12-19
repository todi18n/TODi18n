#include "game/config_editor.h"
#include <algorithm>
#include "game/key_layout.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "game/typing_names.h"
#include "game/key_hints.h"

namespace game {
namespace {
constexpr int kVisibleRows = 5;

void PopLastCodepoint(std::string& s) {
    if (s.empty()) return;
    size_t at = s.size() - 1;
    while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) --at;
    s.erase(at);
}
void Append(std::string& s, char32_t cp) {
    if (cp < 0x80) s += char(cp);
    else if (cp < 0x800) { s += char(0xC0 | (cp >> 6)); s += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += char(0xE0 | (cp >> 12)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
    else { s += char(0xF0 | (cp >> 18)); s += char(0x80 | ((cp >> 12) & 0x3F)); s += char(0x80 | ((cp >> 6) & 0x3F)); s += char(0x80 | (cp & 0x3F)); }
}
std::string Utf8Of(std::u32string_view in) {
    std::string out;
    for (const char32_t c : in) Append(out, c);
    return out;
}
std::u32string DecodeAll(const std::string& s) {
    std::u32string out;
    for (size_t at = 0, n; at < s.size(); at += n) {
        char32_t cp = 0;
        n = NameDecode(s, at, cp);
        if (!n) break;
        out += cp;
    }
    return out;
}
// "12/40 30 %": translated lists of a category.
std::string ProgressTag(const DictCategoryProgress& p) {
    return std::to_string(p.translatedBanks) + "/" + std::to_string(p.banks) + " " + std::to_string(DictPercent(p.translatedBanks, p.banks)) + " %";
}
std::string SymbolText(const std::vector<DictSymbol>& symbols) {
    std::string out;
    for (const auto& sy : symbols) Append(out, sy.cp);
    return out;
}
}  // namespace

ConfigEditor::ConfigEditor() {
    for (int c = 0; c < kDictCategoryCount; ++c)
        if (!DictCategoryGroups(DictCategory(c)).empty()) categoryList_.push_back(DictCategory(c));
    categories_.visible = groups_.visible = entries_.visible = kVisibleRows;
    categories_.SetCount(int(categoryList_.size()));
    LoadProgress();
}

void ConfigEditor::LoadProgress() {
    progress_.clear();
    overall_ = {};
    for (const auto c : categoryList_) {
        progress_.push_back(DictCategoryProgressOf(c));
        const auto& p = progress_.back();
        overall_.banks += p.banks; overall_.translatedBanks += p.translatedBanks;
        overall_.entries += p.entries; overall_.translatedEntries += p.translatedEntries;
    }
}

void ConfigEditor::LoadGroups() {
    groupList_ = DictCategoryGroups(category_);
    groups_.SetCount(int(groupList_.size()));
}

void ConfigEditor::LoadEntries() {
    const auto& g = groupList_[size_t(groups_.cursor)];
    entryCount_ = DictionaryBankSize(g.bank);
    entries_.SetCount(int(entryCount_) + (g.grows ? 1 : 0));
    LoadProgress();   // an edit, Reset or Delete changes the counters
    groupList_ = DictCategoryGroups(category_);   // ... and the translated marks of the group rows
}

void ConfigEditor::Key(EditorKey key) {
    message_.clear();
    jump_.clear();
    ScrollList* list = state_ == EditorState::Categories ? &categories_ : state_ == EditorState::Groups ? &groups_ : state_ == EditorState::Entries ? &entries_ : nullptr;
    if (state_ == EditorState::Symbols && !picker_.empty() && key != EditorKey::Enter && key != EditorKey::Escape && key != EditorKey::Backspace) { PickerKey(key); return; }
    switch (key) {
    case EditorKey::Up:
        if (list) list->Move(-1);
        else if (state_ == EditorState::Confirm) button_ = 0;
        else if (state_ == EditorState::Split && boundary_ > 0) --boundary_;
        return;
    case EditorKey::Down:
        if (list) list->Move(1);
        else if (state_ == EditorState::Confirm) button_ = 1;
        else if (state_ == EditorState::Split && boundary_ + 2 < int(split_.size())) ++boundary_;
        return;
    case EditorKey::Left: case EditorKey::Right:
        if (state_ == EditorState::Split && boundary_ + 1 < int(split_.size())) {   // move the cut between two symbols
            const int to = split_[size_t(boundary_)].end + (key == EditorKey::Left ? -1 : 1);
            if (to > split_[size_t(boundary_)].start && to < split_[size_t(boundary_) + 1].end) {
                split_[size_t(boundary_)].end = to;
                split_[size_t(boundary_) + 1].start = to;
            }
        }
        return;
    case EditorKey::PageUp: if (list) list->Page(-1); return;
    case EditorKey::PageDown: if (list) list->Page(1); return;
    case EditorKey::Home: if (list) list->Home(); return;
    case EditorKey::End: if (list) list->End(); return;
    case EditorKey::Enter: Enter(); return;
    case EditorKey::Escape: Escape(); return;
    case EditorKey::Backspace:
        if (state_ == EditorState::Editing || state_ == EditorState::Symbols) PopLastCodepoint(typed_);
        else Escape();
        return;
    }
}

void ConfigEditor::PickerKey(EditorKey key) {
    const int last = int(picker_.size());   // index of the last cell
    const int page = kGridCols * kGridRows;
    switch (key) {
    case EditorKey::Left: pick_ = std::max(0, pick_ - 1); break;
    case EditorKey::Right: pick_ = std::min(last, pick_ + 1); break;
    case EditorKey::Up: pick_ = pick_ >= kGridCols ? pick_ - kGridCols : 0; break;   // above the first row is the OK cell (Home / End jump to the first / last cell)
    case EditorKey::Down: pick_ = std::min(last, pick_ + kGridCols); break;
    case EditorKey::PageUp: pick_ = std::max(0, pick_ - page); break;
    case EditorKey::PageDown: pick_ = std::min(last, pick_ + page); break;
    case EditorKey::Home: pick_ = 0; break;
    case EditorKey::End: pick_ = last; break;
    default: break;
    }
}

void ConfigEditor::Pick() {
    const char32_t cp = picker_[size_t(pick_ - 1)];
    if (DecodeAll(typed_).size() >= 16) { rejected_ = true; return; }
    Append(typed_, cp);
}

void ConfigEditor::Text(char32_t cp) {
    if (cp >= '0' && cp <= '9') {   // a list: the digits typed are the number of the row to go to (rows are numbered from 1 as listed)
        ScrollList* list = state_ == EditorState::Categories ? &categories_ : state_ == EditorState::Groups ? &groups_ : state_ == EditorState::Entries ? &entries_ : nullptr;
        if (list) {
            std::string next = jump_ + char(cp);
            if (std::stoul(next) > size_t(list->count)) next = std::string(1, char(cp));   // too large: start again with this digit
            const unsigned long row = std::stoul(next);
            if (row >= 1 && row <= size_t(list->count)) { jump_ = next; list->cursor = int(row) - 1; list->Reveal(); message_ = "Go to " + jump_; }
            else rejected_ = true;
            return;
        }
    }
    char32_t deleteKey, resetKey;
    TypingLanguageEditorKeys(deleteKey, resetKey);   // d / r, or the language's own letters (lang editor_delete / editor_reset)
    const bool isDelete = EditorHotKeyFold(cp) == EditorHotKeyFold(deleteKey), isReset = EditorHotKeyFold(cp) == EditorHotKeyFold(resetKey);
    if (state_ == EditorState::EntryView && (isDelete || isReset)) {   // Delete / Reset to default
        const std::string bank = groupList_[size_t(groups_.cursor)].bank;
        if (isDelete) {
            if (!DictionaryDeletable(bank, size_t(entries_.cursor))) { message_ = "Only entries you added can be deleted"; return; }
            action_ = EditorAction::Delete;
        } else {
            if (!DictionaryEdited(bank)) { message_ = "This group has no changes to reset"; return; }
            action_ = EditorAction::Reset;
        }
        button_ = 1;   // the safe choice is preselected
        state_ = EditorState::Confirm;
        return;
    }
    if (state_ == EditorState::Symbols) {
        if (TypingLanguageTelex()) {   // Vietnamese: a combining mark joins the letter before it, and words are apart by spaces
            const std::u32string have = DecodeAll(typed_);
            if (const char32_t composed = have.empty() ? 0 : DictionaryComposeSymbol(have.back(), cp); composed && DictionarySymbolAvailable(composed)) {
                PopLastCodepoint(typed_);
                Append(typed_, composed);
                message_.clear();
                return;
            }
            if (cp == ' ' && !have.empty() && have.back() != U' ' && have.size() < 16) { Append(typed_, cp); message_.clear(); return; }
        }
        if (cp < 32 || cp == 127 || !DictionarySymbolAvailable(cp) || DecodeAll(typed_).size() >= 16) { rejected_ = true; return; }
        Append(typed_, cp);
        message_.clear();
        return;
    }
    if (state_ != EditorState::Editing || cp < 32 || cp == 127) return;
    std::string next = typed_;
    Append(next, cp);
    std::string cells, problem;
    if (!DictionaryTextToCells(next, cells, problem) || cells.size() > kDictionaryMaxTextCells) { rejected_ = true; return; }
    typed_ = std::move(next);
    message_.clear();
}

void ConfigEditor::StartPicker() {
    pick_ = 0;
    picker_.clear();
    if (state_ == EditorState::Symbols) picker_ = TypingLanguageSymbolList();
}

void ConfigEditor::Enter() {
    switch (state_) {
    case EditorState::Categories:
        if (categoryList_.empty()) return;
        category_ = categoryList_[size_t(categories_.cursor)];
        groups_ = ScrollList{}; groups_.visible = kVisibleRows;
        LoadGroups();
        state_ = EditorState::Groups;
        return;
    case EditorState::Groups:
        if (groupList_.empty()) return;
        entries_ = ScrollList{}; entries_.visible = kVisibleRows;
        LoadEntries();
        state_ = EditorState::Entries;
        return;
    case EditorState::Entries:
        adding_ = groupList_[size_t(groups_.cursor)].grows && size_t(entries_.cursor) == entryCount_;
        state_ = EditorState::EntryView;
        if (adding_) { typed_.clear(); symbols_.clear(); state_ = DictionaryHasSymbols() ? EditorState::Symbols : EditorState::Editing; StartPicker(); }
        return;
    case EditorState::EntryView:
        typed_.clear();
        symbols_.clear();
        state_ = DictionaryHasSymbols() ? EditorState::Symbols : EditorState::Editing;
        StartPicker();
        return;
    case EditorState::Symbols:
        if (!picker_.empty() && pick_ > 0) { Pick(); return; }
        if (typed_.empty()) { message_ = "Type the new symbols first"; return; }
        symbols_ = DecodeAll(typed_);
        typed_.clear();
        if (TypingLanguageTelex()) {   // the Telex follows from the letters: it is offered as the text
            std::string problem;
            std::vector<DictSymbol> spans;
            if (!DictionaryTelex(symbols_, typed_, spans, problem)) { typed_ = Utf8Of(symbols_); symbols_.clear(); message_ = problem; return; }
        }
        state_ = EditorState::Editing;
        return;
    case EditorState::Editing:
        if (typed_.empty()) { message_ = "Type the new text first"; return; }
        Finish();
        return;
    case EditorState::Split:
        ToConfirm();
        return;
    case EditorState::Confirm: {
        if (button_ == 1) { Escape(); return; }
        const std::string bank = groupList_[size_t(groups_.cursor)].bank;
        std::string problem;
        if (action_ != EditorAction::Save) {
            const bool del = action_ == EditorAction::Delete;
            action_ = EditorAction::Save;
            if (del && !DictionaryDeleteEntry(bank, size_t(entries_.cursor), problem)) { message_ = problem; state_ = EditorState::EntryView; return; }
            if (!del) DictionaryReset(bank);
            const bool wrote = DictionarySaveUser();
            LoadEntries();
            if (entries_.cursor >= entries_.count) entries_.cursor = entries_.count - 1;
            entries_.Reveal();
            state_ = EditorState::Entries;
            message_ = !wrote ? "Done, but the file could not be written" : del ? "Entry deleted" : DictionaryShipped(bank) ? "Group reset to the shipped words" : "Group reset to the English text";
            return;
        }
        const int at = adding_ ? DictionaryAddEntry(bank, typed_, split_, problem) : DictionaryEditEntry(bank, size_t(entries_.cursor), typed_, split_, problem);
        if (at < 0) { message_ = problem; state_ = EditorState::Editing; return; }
        const bool saved = DictionarySaveUser();
        LoadEntries();
        entries_.cursor = at; entries_.Reveal();
        adding_ = false;
        symbols_.clear(); split_.clear();
        state_ = EditorState::EntryView;
        message_ = saved ? "Saved" : "Saved, but the file could not be written";
        return;
    }
    }
}

void ConfigEditor::Escape() {
    message_.clear();
    switch (state_) {
    case EditorState::Categories: done_ = true; return;
    case EditorState::Groups: state_ = EditorState::Categories; return;
    case EditorState::Entries: state_ = EditorState::Groups; return;
    case EditorState::EntryView: state_ = EditorState::Entries; return;
    case EditorState::Editing: case EditorState::Confirm: case EditorState::Symbols: case EditorState::Split:
        symbols_.clear(); split_.clear();
        if (action_ != EditorAction::Save) { action_ = EditorAction::Save; state_ = EditorState::EntryView; return; }
        typed_.clear();
        state_ = adding_ ? EditorState::Entries : EditorState::EntryView;
        adding_ = false;
        return;
    }
}

void ConfigEditor::Finish() {
    split_.clear();
    if (!symbols_.empty()) {
        std::string cells, problem;
        if (!DictionaryTextToCells(typed_, cells, problem)) { message_ = problem; return; }
        if (TypingLanguageTelex()) {   // one way to type it: the Telex of the symbols, as the game's own words are typed
            std::string want;
            std::vector<DictSymbol> spans;
            DictionaryTelex(symbols_, want, spans, problem);
            if (cells != want) { message_ = Utf8Of(symbols_) + " is typed " + want; return; }
        }
        if (symbols_.size() > cells.size()) { message_ = "There are more symbols than letters"; return; }
        split_ = DictionarySplitSymbols(symbols_, cells, splitSure_);
        if (!splitSure_ && split_.size() > 1) { boundary_ = 0; state_ = EditorState::Split; return; }
    }
    ToConfirm();
}

void ConfigEditor::ToConfirm() {
    const std::string bank = groupList_[size_t(groups_.cursor)].bank;
    const int ignore = adding_ ? -1 : entries_.cursor;
    if (const int twin = DictionaryRepeatOf(bank, ignore, typed_, split_); twin >= 0) {
        DictRecord other;
        DictionaryEntry(bank, size_t(twin), other);
        message_ = "Not saved: this list already has " + (other.symbols.empty() ? std::string() : SymbolText(other.symbols) + " ") + other.text +
                   " as entry " + std::to_string(twin + 1);
        state_ = EditorState::Editing;
        return;
    }
    sameReading_ = DictionarySameReading(bank, ignore, typed_, split_);
    button_ = 0;
    state_ = EditorState::Confirm;
}

std::string ConfigEditor::SplitLine(bool withMarker) const {
    std::string cells, problem, out;
    DictionaryTextToCells(typed_, cells, problem);
    for (size_t i = 0; i < split_.size(); ++i) {
        if (i) out += (withMarker && int(i) == boundary_ + 1) ? "  |  " : "  ";
        Append(out, split_[i].cp);
        out += '=';
        out += DictionaryCellsToText(cells.substr(size_t(split_[i].start), size_t(split_[i].end - split_[i].start)));
    }
    return out;
}

EditorView ConfigEditor::View() const {
    EditorView v;
    v.state = state_;
    v.message = message_;
    const EditorHelp select{"SELECT:", {"Up", "Down"}}, ok{"OK:", {"Enter"}}, back{"BACK:", {game::kEscapeName}};
    // In the lists Backspace goes back too (while typing it deletes): there the other platforms show its wide cap, Android only the plain
    // F9 cap (F9 stands in for Esc there).
#ifdef __ANDROID__
    const EditorHelp& listBack = back;
#else
    const EditorHelp listBack{"BACK:", {"BkspWide"}};
#endif
    if (state_ == EditorState::Entries || state_ == EditorState::EntryView || state_ == EditorState::Editing || state_ == EditorState::Confirm)
        v.warning = DictQuizWarning(groupList_[size_t(groups_.cursor)].bank);
    switch (state_) {
    case EditorState::Categories:
        v.title = "Dictionary Configuration";
        for (size_t i = 0; i < categoryList_.size(); ++i) {
            const auto& p = progress_[i];
            v.items.push_back(DictCategoryTitle(categoryList_[i]));
            v.tags.push_back(ProgressTag(p));
            v.untranslated.push_back(p.translatedBanks < p.banks);
        }
        if (overall_.banks > 0 && overall_.translatedBanks < overall_.banks)
            v.info = {std::to_string(DictPercent(overall_.translatedBanks, overall_.banks)) + " % translated", "Yellow = still English"};
        v.list = categories_;
        v.help = {select, ok, listBack};
        break;
    case EditorState::Groups: {
        v.title = DictCategoryTitle(category_);
        bool anyEnglish = false;
        for (const auto& g : groupList_) {
            v.items.push_back(g.hint.empty() ? g.title : g.title + ": " + g.hint);
            v.tags.push_back(g.translated ? (g.translatedEntries < g.entries ? std::to_string(g.translatedEntries) + "/" + std::to_string(g.entries) : std::string()) : "EN");
            v.untranslated.push_back(!g.translated);
            anyEnglish = anyEnglish || !g.translated;
        }
        if (anyEnglish) v.info = {"EN: still the English text. Edit its entries to translate it."};
        v.list = groups_;
        v.help = {select, ok, listBack};
        break;
    }
    case EditorState::Entries: {
        const auto& g = groupList_[size_t(groups_.cursor)];
        bool anyEnglish = false;
        v.title = g.title;
        for (size_t i = 0; i < entryCount_; ++i) {
            DictRecord r;
            DictionaryEntry(g.bank, i, r);
            const std::string role = DictEntryRole(g.bank, int(i), int(r.flags));
            const bool english = DictionaryEntryUntranslated(g.bank, i);
            v.items.push_back((role.empty() ? std::to_string(i + 1) : role) + ": " + (english ? DictionaryEntryEnglish(g.bank, i) : r.text));
            v.tags.push_back(english ? "EN" : std::string());
            v.untranslated.push_back(english);
            anyEnglish = anyEnglish || english;
        }
        if (anyEnglish) v.info = {"EN: this entry still is the English text."};
        if (g.grows) v.items.push_back("Add new entry");
        v.list = entries_;
        v.help = {select, ok, listBack};
        break;
    }
    case EditorState::EntryView: case EditorState::Editing: case EditorState::Confirm: case EditorState::Symbols: case EditorState::Split: {
        const auto& g = groupList_[size_t(groups_.cursor)];
        v.isList = false;
        v.title = g.title;
        DictRecord r;
        const bool have = !adding_ && DictionaryEntry(g.bank, size_t(entries_.cursor), r);
        const std::string role = have ? DictEntryRole(g.bank, entries_.cursor, int(r.flags)) : std::string();
        if (have) if (std::string english = DictionaryEntryEnglish(g.bank, size_t(entries_.cursor)); !english.empty()) r.text = std::move(english);   // the source, readable
        if (state_ == EditorState::EntryView) {
            if (!role.empty()) v.lines.push_back(role);
            if (have && DictionaryEntryUntranslated(g.bank, size_t(entries_.cursor))) v.lines.push_back("(English text, not translated yet)");
            if (!r.symbols.empty()) v.lines.push_back(SymbolText(r.symbols));
            v.lines.push_back(r.text);
            v.help = {{"EDIT:", {"Enter"}}};
            char32_t deleteKey, resetKey;
            TypingLanguageEditorKeys(deleteKey, resetKey);
            std::string deleteCap, resetCap;
            Append(deleteCap, EditorHotKeyUpper(deleteKey));
            Append(resetCap, EditorHotKeyUpper(resetKey));
            if (have && DictionaryDeletable(g.bank, size_t(entries_.cursor))) v.help.push_back({"DELETE:", {deleteCap}});   // only your own additions
            v.help.push_back({"RESET:", {resetCap}});
            v.help.push_back(listBack);
        } else if (state_ == EditorState::Symbols) {
            v.lines.push_back(have && !r.symbols.empty() ? "Symbols now: " + SymbolText(r.symbols) : std::string(have ? "Symbols now: none" : "New entry"));
            v.lines.push_back("Type the new symbols");
            v.typed = typed_;
            v.help = picker_.empty() ? std::vector<EditorHelp>{{"ACCEPT:", {"Enter"}}, back} : std::vector<EditorHelp>{{"MOVE:", {"Left", "Right"}}, {"ADD:", {"Enter"}}, {"REMOVE:", {"Bksp"}}, back};
            if (!picker_.empty()) {
                v.lines.back() = "Pick with the arrow keys; OK accepts";
                v.grid.cols = kGridCols; v.grid.rows = kGridRows;
                v.grid.totalRows = (int(picker_.size()) + 1 + kGridCols - 1) / kGridCols;
                const int cursorRow = pick_ / kGridCols;
                v.grid.firstRow = std::clamp(cursorRow - kGridRows / 2, 0, std::max(0, v.grid.totalRows - kGridRows));
                for (int i = v.grid.firstRow * kGridCols; i < (v.grid.firstRow + kGridRows) * kGridCols && i <= int(picker_.size()); ++i)
                    v.grid.cells.push_back(i == 0 ? std::string("OK") : Utf8Of(std::u32string(1, picker_[size_t(i - 1)])));
                v.grid.cursor = pick_ - v.grid.firstRow * kGridCols;
            }
        } else if (state_ == EditorState::Split) {
            v.lines = {"Which letters belong to which symbol?", SplitLine(true)};
            v.help = {{"CUT:", {"Left", "Right"}}, select, {"ACCEPT:", {"Enter"}}, back};
        } else if (state_ == EditorState::Editing) {
            v.lines.push_back(have ? r.text : "New entry");
            if (!symbols_.empty()) v.lines.push_back("Symbols: " + Utf8Of(symbols_));
            v.typed = typed_;
            v.help = {{"ACCEPT:", {"Enter"}}, back};
        } else {
            if (action_ == EditorAction::Delete) { v.lines = {"Delete this entry?", r.text}; v.buttons = {"Delete", "Cancel"}; }
            else if (action_ == EditorAction::Reset) { v.lines = {DictionaryShipped(g.bank) ? "Reset this group to the shipped words?" : "Reset this group to the English text?", "Your changes to it are lost."}; v.buttons = {"Reset", "Cancel"}; }
            else {
                v.lines = {"Old: " + (have ? (r.symbols.empty() ? std::string() : SymbolText(r.symbols) + " ") + r.text : std::string("-")),
                           "New: " + (symbols_.empty() ? std::string() : Utf8Of(symbols_) + " ") + typed_};
                if (!split_.empty()) v.lines.push_back(SplitLine(false));
                if (sameReading_ >= 0) v.lines.push_back("Same letters as entry " + std::to_string(sameReading_ + 1) + "; both stay");
                v.buttons = {"Save", "Cancel"};
            }
            v.button = button_;
            v.help = {select, ok};
        }
        break;
    }
    }
    return v;
}
}  // namespace game
