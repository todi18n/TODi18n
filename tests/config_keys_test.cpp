// Every key the Configuration Mode editor lists in its left-hand key help (EditorView::help) must work: the host must not
// drop it (play.cpp's pause handling once swallowed Esc, see play::TypingEscapeDropped) and the editor must react to it.
// Usage: config_keys_test <lang-dir>
#include <cstdio>
#include "game/string_join.h"
#include <filesystem>
#include <functional>
#include <string>
#include "game/config_editor.h"
#include "game/typing_dictionary.h"
#include "game/typing_language.h"
#include "port/play/keyboard.h"

using namespace game;
static int g_failures = 0, g_checked = 0;
static void Require(bool ok, const std::string& what) { ++g_checked; if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++g_failures; } }

// What the editor shows that a key can change.
static std::string Snapshot(const ConfigEditor& e) {
    const auto v = e.View();
    return std::string(e.Done() ? "done|" : "") + std::to_string(int(v.state)) + "|" + std::to_string(v.list.cursor) + "|" + v.typed + "|" + std::to_string(v.grid.cursor) + "|" + std::to_string(v.button) + "|" + v.message + "|" + v.title;
}

// The host's route for a key cap name while the editor is open (typing gameplay is on there). Returns false when the host drops the key.
static bool Press(ConfigEditor& e, const std::string& cap) {
    const bool gameplay = true, textField = true;   // PortTypingNameActive() is true while the editor is open
    if (cap == "Esc") {
        if (play::TypingEscapeDropped(gameplay, textField)) return false;
        e.Key(EditorKey::Escape);
    } else if (cap == "Up") e.Key(EditorKey::Up);
    else if (cap == "Down") e.Key(EditorKey::Down);
    else if (cap == "Left") e.Key(EditorKey::Left);
    else if (cap == "Right") e.Key(EditorKey::Right);
    else if (cap == "Enter") e.Key(EditorKey::Enter);
    else if (cap == "Bksp" || cap == "BkspWide") e.Key(EditorKey::Backspace);   // BkspWide: the wide Backspace cap that shows BACK in the lists
    else if (cap.size() >= 1 && cap.size() <= 4) {   // a letter cap (Delete / Reset): the character is typed
        char32_t cp = static_cast<unsigned char>(cap[0]);
        if (cp >= 'A' && cp <= 'Z') cp += 32;
        e.Text(cp);
    } else return false;
    return true;
}

// Reach a state with `setup`, then press every cap of its help on a fresh editor (the key may leave the state).
static void CheckState(const std::string& name, const std::function<void(ConfigEditor&)>& setup) {
    std::vector<std::string> caps;
    {
        ConfigEditor e; setup(e);
        for (const auto& h : e.View().help) for (const auto& k : h.keys) caps.push_back(k);
    }
    Require(!caps.empty(), name + ": the state shows key help");
    for (const auto& cap : caps) {
        ConfigEditor e; setup(e);
        // an arrow key at the edge of a list / the first or last button legitimately does nothing: step the other way first
        const char* opposite = cap == "Up" ? "Down" : cap == "Down" ? "Up" : cap == "Left" ? "Right" : cap == "Right" ? "Left" : nullptr;
        if (opposite) {
            const std::string at = Snapshot(e);
            Press(e, cap);
            if (Snapshot(e) == at) Press(e, opposite);
            else { ConfigEditor f; setup(f); e = std::move(f); }
        }
        const std::string before = Snapshot(e);
        const bool routed = Press(e, cap);
        Require(routed, Join({name, ": host drops key '", cap, "'"}));
        Require(routed && Snapshot(e) != before, Join({name, ": key '", cap, "' does nothing"}));
    }
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "lang";
    Require(TypingLanguageSet("", dir), "load English");
    const auto tmp = std::filesystem::temp_directory_path() / "config-keys-test";
    std::filesystem::create_directories(tmp);
    DictionarySetUserPrefix((tmp / "save").string());
    DictionaryResetAll();
    const auto Enter = [](ConfigEditor& e) { e.Key(EditorKey::Enter); };
    CheckState("categories", [](ConfigEditor&) {});
    CheckState("groups", [&](ConfigEditor& e) { Enter(e); });
    CheckState("entries", [&](ConfigEditor& e) { Enter(e); Enter(e); });
    CheckState("entry view", [&](ConfigEditor& e) { Enter(e); Enter(e); Enter(e); });
    CheckState("editing (empty)", [&](ConfigEditor& e) { Enter(e); Enter(e); Enter(e); Enter(e); });
    CheckState("editing (typed)", [&](ConfigEditor& e) { Enter(e); Enter(e); Enter(e); Enter(e); e.Text('h'); e.Text('i'); });
    CheckState("confirm save", [&](ConfigEditor& e) { Enter(e); Enter(e); Enter(e); Enter(e); e.Text('h'); e.Text('i'); Enter(e); });
    CheckState("confirm reset", [&](ConfigEditor& e) { Enter(e); Enter(e); Enter(e); e.Text('r'); });
    // the Escape rule itself: dropped in plain typing gameplay (pause moved to F10), kept for text fields and outside gameplay
    Require(play::TypingEscapeDropped(true, false), "Esc is dropped in plain typing gameplay");
    Require(!play::TypingEscapeDropped(true, true), "Esc reaches a text field / the editor");
    Require(!play::TypingEscapeDropped(false, false), "Esc outside typing gameplay is untouched");
    std::printf("%d checks, %d failures\n", g_checked, g_failures);
    return g_failures ? 1 : 0;
}
