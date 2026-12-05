#include "../src/game/typing_vscpu_brain.h"
#include <cstdio>
#include <cstdlib>

using namespace vscpu;

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

struct Fake : World {
    int tgt[2] = {-1, -1};
    Prompt locked[2];
    int single = -1, freeP = -1;
    uint32_t seed = 12345, fr = 0;
    int target(int s) override { return tgt[s]; }
    Prompt lockedPrompt(int s) override { return locked[s]; }
    int singleLetterPrompt(int) override { return single; }
    int freePrompt(int) override { return freeP; }
    uint32_t rand() override { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7FFF; }
    uint32_t frame() override { return fr; }
    int mode = 0; bool script = false, hold = false;
    int chapterMode() override { return mode; }
    bool scriptTyping() override { return script; }
    bool sceneHold() override { return hold; }
};

Prompt prompt(int typed, char next, int par = 60) {
    Prompt p; p.valid = true; p.typed = typed; p.next = next; p.par = par; return p;
}

// Run a locked slot for n frames, count events.
struct Count { int chars = 0, specials = 0, retargets = 0, locks = 0; };
Count run(Brain& b, Fake& w, int frames) {
    Count c;
    for (int i = 0; i < frames; ++i) {
        ++w.fr;
        Events e = b.step(w);
        c.chars += e.character; c.specials += e.special; c.retargets += e.retarget; c.locks += e.lock;
    }
    return c;
}
}  // namespace

int main() {
    // skill table
    CHECK(skillOf(0).p0 == 2 && skillOf(0).p3 == 3 && skillOf(0).p4 == 2);
    CHECK(skillOf(4).p0 == 5 && skillOf(4).p4 == 5);

    // WAIT: A CITIZEN (P3 = 3): limit 200/3 = 66 frames, LOCK on the 66th, counter reset
    {
        Fake w; Brain b(0, 1);
        int lockAt = -1;
        for (int i = 1; i <= 80 && lockAt < 0; ++i) if (b.step(w).lock) lockAt = i;
        CHECK(lockAt == 66);
        CHECK(b.idleCounter() == 0);
    }
    // chapter 3 (mode 2) with the script set piece and the scene hold: the WAIT doubles (132 frames); either flag alone does not
    {
        Fake w; w.mode = 2; w.script = w.hold = true; Brain b(0, 1);
        int lockAt = -1;
        for (int i = 1; i <= 200 && lockAt < 0; ++i) if (b.step(w).lock) lockAt = i;
        CHECK(lockAt == 132);
        Fake w2; w2.mode = 2; w2.script = true; Brain b2(0, 1);
        lockAt = -1;
        for (int i = 1; i <= 200 && lockAt < 0; ++i) if (b2.step(w2).lock) lockAt = i;
        CHECK(lockAt == 66);
        Fake w3; w3.mode = 3; w3.script = w3.hold = true; Brain b3(0, 1);   // other chapters never double
        lockAt = -1;
        for (int i = 1; i <= 200 && lockAt < 0; ++i) if (b3.step(w3).lock) lockAt = i;
        CHECK(lockAt == 66);
    }
    // chapter 5 (mode 4) with the script flag: A CITIZEN's accuracy slip presses SPECIAL only for a special-state owner, 1 time in 13
    {
        Fake w; w.mode = 4; w.script = true; w.tgt[1] = 0; w.locked[1] = prompt(0, 'A'); Brain b(0, 1);
        Count c = run(b, w, 20000);
        CHECK(c.chars > 300 && c.specials == 0);
        Fake w2; w2.mode = 4; w2.script = true; w2.tgt[1] = 0; w2.locked[1] = prompt(0, 'A'); w2.locked[1].ownerSpecialState = true; Brain b2(0, 1);
        Count c2 = run(b2, w2, 60000);
        CHECK(c2.specials > 0 && c2.specials < c2.chars / 20);
    }
    // Locked, A CITIZEN: one success per ~17 frames -> ~3.5 chars/s at 60 fps (spec section 6)
    {
        Fake w; w.tgt[1] = 0; w.locked[1] = prompt(0, 'A'); Brain b(0, 1);
        Count c = run(b, w, 6000);                    // 100 s
        double rate = (c.chars + c.specials) / 100.0;
        std::printf("opp0 rate %.2f /s, special share %.3f\n", rate, double(c.specials) / (c.chars + c.specials));
        CHECK(rate > 3.0 && rate < 4.2);
        double sp = double(c.specials) / (c.chars + c.specials);
        CHECK(sp > 0.3 / 15 && sp < 2.5 / 15);        // accuracy 1/15 for P4 = 2
    }
    // A locked slot without a prompt object (lockedPrompt == 0): no event for opponents 2-4 successes
    {
        Fake w; w.tgt[1] = 0; Brain b(2, 1);          // locked[1].valid == false
        Count c = run(b, w, 2000);
        CHECK(c.chars == 0 && c.specials == 0);
    }
    // H2: digits / punctuation are SPECIAL 13 of 14 times
    {
        Fake w; w.tgt[1] = 0; w.locked[1] = prompt(0, '7'); Brain b(2, 1);
        Count c = run(b, w, 30000);
        int n = c.chars + c.specials;
        CHECK(n > 100);
        double sp = double(c.specials) / n;
        std::printf("opp2 digit special share %.3f (expect %.3f)\n", sp, 13.0 / 14);
        CHECK(sp > 0.88 && sp < 0.97);
    }
    // H3: a single-letter prompt is retargeted to
    {
        Fake w; w.tgt[1] = 0; w.locked[1] = prompt(0, 'A'); w.single = 5; Brain b(3, 1);
        Count c = run(b, w, 3000);
        CHECK(c.retargets > 0 && c.chars == 0 && c.specials == 0);
    }
    // H4: steals the human's target while the human typed < 3 characters
    {
        Fake w; w.tgt[1] = 0; w.tgt[0] = 3; w.locked[1] = prompt(0, 'A'); w.locked[0] = prompt(1, 'B'); Brain b(4, 1);
        bool stole = false;
        for (int i = 0; i < 3000 && !stole; ++i) { ++w.fr; Events e = b.step(w); if (e.retarget && e.retargetTo == 3) stole = true; }
        CHECK(stole);
    }
    // H4: same target, human is >5 characters ahead -> moves to a free prompt
    {
        Fake w; w.tgt[1] = 3; w.tgt[0] = 3; w.locked[1] = prompt(0, 'A'); w.locked[0] = prompt(8, 'B'); w.freeP = 7; Brain b(4, 1);
        bool moved = false;
        for (int i = 0; i < 3000 && !moved; ++i) { ++w.fr; Events e = b.step(w); if (e.retarget && e.retargetTo == 7) moved = true; }
        CHECK(moved);
    }
    // H1: first mistake starts special-key mashing (SPECIAL every 10th frame) until it stops
    {
        Fake w; w.tgt[1] = 0; w.locked[1] = prompt(0, 'A'); Brain b(1, 1);
        Count c = run(b, w, 20000);
        CHECK(c.specials > 0 && c.chars > 0);
    }
    // tick(): pause and "not running" produce no events and clear the idle counter
    {
        Fake w; Brain b(0, 1);
        CHECK(!b.tick(w, true, false, true).forceLives);
        CHECK(!b.tick(w, false, true, true).forceLives);
        CHECK(!b.tick(w, false, false, false).forceLives);
        CHECK(b.tick(w, false, false, true).forceLives);
    }
    std::printf(failures ? "FAILED\n" : "ok\n");
    return failures ? 1 : 0;
}
