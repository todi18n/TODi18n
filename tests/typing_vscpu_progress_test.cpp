#include "game/typing_vscpu_progress.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main() {
    vscpu::Progress p;
    CHECK(p.unlocked() == 1 && p.open(0) && !p.open(1));
    CHECK(p.recordWin(0, 1));
    CHECK(!p.recordWin(0, 1));            // not new the second time
    CHECK(p.bits[0] == 0x01 && p.cleared(0, 1) && !p.cleared(0, 2));
    CHECK(p.recordWin(0, 2) && p.unlocked() == 1);
    CHECK(p.recordWin(0, 5) && p.unlocked() == 2 && p.open(1) && !p.open(2));   // three different chapters
    CHECK(p.wins(0) == 3);
    CHECK(!p.recordWin(5, 1) && !p.recordWin(-1, 1) && !p.recordWin(0, 0) && !p.recordWin(0, 7));
    // the fifth opponent needs opponents 1-4 at >= 3 each; wins against the fifth open nothing
    p.bits[1] = 0x07; p.bits[2] = 0x0B; p.bits[3] = 0x03;   // opponent 4 has only two
    CHECK(p.unlocked() == 4 && !p.allOpen());
    p.bits[4] = 0x3F;
    CHECK(p.unlocked() == 4);
    p.bits[3] = 0x23;                     // third win -> all five open
    CHECK(p.unlocked() == 5 && p.allOpen());
    p.bits[0] = 0xC1;                     // bits above 0x3F do not count
    CHECK(p.wins(0) == 1);
    CHECK(vscpu::humanWon(4, 3) && !vscpu::humanWon(3, 3) && !vscpu::humanWon(3, 4));
    std::puts(fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
