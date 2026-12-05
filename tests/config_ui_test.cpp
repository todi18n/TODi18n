// ScrollList: cursor movement, window following, ends, paging.
#include <cstdio>
#include <cstdlib>
#include "game/config_ui.h"
using namespace game;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
int main() {
    ScrollList l; l.visible = 5; l.SetCount(12);
    CHECK(l.cursor == 0 && l.offset == 0 && !l.MoreAbove() && l.MoreBelow());
    for (int i = 0; i < 4; ++i) CHECK(l.Move(1));
    CHECK(l.cursor == 4 && l.offset == 0);              // still in the first window
    CHECK(l.Move(1) && l.cursor == 5 && l.offset == 1);  // scrolls by one row
    CHECK(l.MoreAbove() && l.MoreBelow());
    l.End(); CHECK(l.cursor == 11 && l.offset == 7 && !l.MoreBelow());
    CHECK(!l.Move(1));                                   // stops at the end
    CHECK(l.Move(1, true) && l.cursor == 0 && l.offset == 0);  // wraps when asked
    CHECK(l.Move(-1, true) && l.cursor == 11 && l.offset == 7);
    l.Home(); CHECK(l.Page(1) && l.cursor == 5 && l.offset == 1);
    CHECK(l.Page(1) && l.cursor == 10 && l.offset == 6);
    CHECK(l.Page(1) && l.cursor == 11);                  // clamped
    CHECK(l.Page(-9) && l.cursor == 0 && l.offset == 0);
    l.Home(); l.Move(7); CHECK(l.cursor == 7 && l.offset == 3);
    l.Page(-1); CHECK(l.cursor == 2 && l.offset == 2);   // the window follows the cursor up
    l.Home(); CHECK(l.cursor == 0 && l.offset == 0);
    l.End(); CHECK(l.cursor == 11 && l.offset == 7);
    l.SetCount(3); CHECK(l.offset == 0 && !l.MoreBelow());  // fewer than visible: no scrolling
    l.cursor = 2; l.SetCount(1); CHECK(l.cursor == 0);   // shrinking keeps the cursor valid
    l.SetCount(0); CHECK(!l.Move(1) && l.cursor == 0);
    std::puts("config_ui_test ok");
    return 0;
}
