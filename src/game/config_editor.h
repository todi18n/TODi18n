#pragma once
// The state machine of Configuration Mode's editor (docs/tod-parity/config-mode/PLAN.md section 3). Pure logic: it works on the
// active language's dictionary (typing_dictionary.h), takes keys and typed characters, and exposes what the screen should show.
#include <string>
#include <vector>
#include "game/config_ui.h"
#include "game/typing_catalogue.h"
#include "game/typing_dictionary.h"

namespace game {

enum class EditorState { Categories, Groups, Entries, EntryView, Editing, Confirm, Symbols, Split };   // Symbols / Split: reference-line languages only
enum class EditorAction { Save, Delete, Reset };   // what the Confirm screen is about
enum class EditorKey { Up, Down, PageUp, PageDown, Home, End, Enter, Escape, Backspace, Left, Right };

struct EditorHelp { std::string action; std::vector<std::string> keys; };   // "SELECT:" + keycaps "Up" "Down"

// The symbol picker of the Symbols step (arrow keys over the atlas, for players without an IME): the visible page of a grid whose first
// cell is "OK" (accept the symbols typed so far), followed by every symbol of the language's atlas.
struct EditorGrid {
    std::vector<std::string> cells;       // UTF-8, one per cell of the visible rows
    int cols = 0, rows = 0;
    int cursor = 0;                       // index into `cells`
    int firstRow = 0, totalRows = 0;      // scroll position, for the scroll bar and the page counter
};

struct EditorView {
    EditorState state = EditorState::Categories;
    std::string title;                    // the panel's title bar
    bool isList = true;                   // Categories, Groups, Entries: `items` + `list`
    std::vector<std::string> items;
    // Per row of a list, parallel to `items` (may be empty): `tags` is a short text drawn at the row's right end ("12/40 30 %" on a
    // category, "EN" on a bank or entry that still is the English text); `untranslated` draws the row in the amber of the warnings.
    std::vector<std::string> tags;
    std::vector<bool> untranslated;
    ScrollList list;
    std::vector<std::string> lines;       // the other states: text lines (entry, old / new, ...)
    EditorGrid grid;                      // Symbols: the picker (empty cells: the language has no symbol map)
    std::string typed;                    // Editing: the text typed so far
    std::vector<std::string> buttons;     // Confirm: "Save", "Cancel"
    int button = 0;
    std::vector<std::string> info;        // left panel, below the key help: translation progress and what the amber rows mean
    std::string warning;                  // left panel (where the instructor stands in the tutorial): a problem with the open group
    std::string message;                  // one-line notice (errors, "Saved")
    std::vector<EditorHelp> help;
};

class ConfigEditor {
public:
    ConfigEditor();
    void Key(EditorKey key);
    void Text(char32_t codepoint);        // a typed character (Editing); digits in a list jump to that row ("12" = the 12th entry)
    bool Done() const { return done_; }   // Escape at the top level
    EditorView View() const;
    EditorState State() const { return state_; }
    // Where the cursors are, as one number: the screen plays its move sound when a key changed it.
    int Position() const { return int(state_) * 100000 + categories_.cursor * 4000 + groups_.cursor * 200 + entries_.cursor + button_ * 7919 + boundary_ * 104729 + pick_ * 1299709; }
    static constexpr int kGridCols = 14, kGridRows = 3;
    bool TextRejected() const { return rejected_; }   // the last typed character was refused (play the "key not available" sound)
    void ClearRejected() { rejected_ = false; }

private:
    void Enter(), Escape();
    void LoadGroups(), LoadEntries(), LoadProgress();
    std::vector<DictCategoryProgress> progress_;   // per entry of categoryList_ (recomputed after every change)
    DictCategoryProgress overall_;
    void PickerKey(EditorKey key);
    void StartPicker();
    void Pick();      // Enter on a symbol cell: add it to the typed symbols
    void Reading();   // symbols typed (or none needed): go on to the reading / text field
    void Finish();    // text typed: the split (if unsure) and the confirm screen
    void ToConfirm(); // the confirm screen, unless the entry repeats another of its list (then back to the text, with the message)
    std::string SplitLine(bool withMarker) const;
    EditorState state_ = EditorState::Categories;
    ScrollList categories_, groups_, entries_;
    std::vector<DictGroup> groupList_;
    DictCategory category_ = DictCategory::Pools;
    std::vector<DictCategory> categoryList_;
    size_t entryCount_ = 0;
    bool adding_ = false;
    std::vector<char32_t> picker_;         // Symbols: the symbols the atlas offers
    int pick_ = 0;                         // ... the cursor: 0 is the OK cell, i + 1 is picker_[i]
    std::u32string symbols_;               // reference-line languages: the symbols typed first
    std::vector<DictSymbol> split_;        // ... and how they lie over the text
    bool splitSure_ = true;
    int boundary_ = 0;                     // Split: the symbol whose end moves with Left / Right
    EditorAction action_ = EditorAction::Save;
    std::string typed_, message_;
    std::string jump_;                     // the digits typed in a list (Key clears them)
    int button_ = 0;
    int sameReading_ = -1;                 // Confirm: another entry with these letters under other symbols (told, not refused)
    bool done_ = false, rejected_ = false;
};

}  // namespace game
