#include "port/play/keyboard_setup.h"
#include "port/play/pause_menu.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {
int checks = 0;
void Require(bool ok, const char* why) {
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", why);
        std::exit(1);
    }
}
using R = play::KeyboardSetup::Result;
}  // namespace

int main() {
    {  // two keyboards: P1 Enter, P2 Enter
        play::KeyboardSetup s;
        s.Open();
        Require(s.IsOpen() && s.Step() == 0 && s.Note().empty(), "opens waiting for player 1");
        Require(s.Press(7, "Laptop", false, false) == R::None && s.Step() == 0, "a non-Enter key does nothing");
        Require(s.Press(7, "Laptop", true, false) == R::None && s.Step() == 1 && s.Id(0) == 7, "player 1 chosen");
        Require(s.Press(7, "Laptop", true, false) == R::None && s.Step() == 1 && !s.Note().empty(), "same keyboard is refused");
        Require(s.Press(9, "USB", true, false) == R::Done && !s.IsOpen(), "player 2 completes the setup");
        Require(s.Id(1) == 9 && s.Name(0) == "Laptop" && s.Name(1) == "USB", "ids and names kept");
    }
    {  // a merged input device (id 0) cannot be told apart
        play::KeyboardSetup s;
        s.Open();
        Require(s.Press(0, "", true, false) == R::None && s.Step() == 0 && !s.Note().empty(), "id 0 is explained, not accepted");
    }
    {  // Esc cancels at either step
        play::KeyboardSetup s;
        s.Open();
        s.Press(7, "Laptop", true, false);
        Require(s.Press(7, "Laptop", false, true) == R::Cancelled && !s.IsOpen(), "Esc cancels");
    }
    {  // settings round trip
        const auto path = std::filesystem::temp_directory_path() / "keyboard_setup_test.ini";
        play::Settings a;
        a.typingKeyboard[0] = "Laptop Keyboard";
        a.typingKeyboard[1] = "USB Keyboard";
        Require(a.Save(path.string()), "saved");
        play::Settings b;
        Require(b.Load(path.string()) && b == a, "reloaded");
        Require(b.typingKeyboard[1] == "USB Keyboard", "name survives");
        std::filesystem::remove(path);
    }
    std::printf("keyboard_setup_test: %d checks passed\n", checks);
    return 0;
}
