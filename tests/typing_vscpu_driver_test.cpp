#include "../src/game/typing_vscpu_driver.h"
#include <cstdio>
using namespace vscpu;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static void sceneFlags() {
    auto f = [](int c, int s, int t) { return vscpu::SceneFlags(c, s, t); };
    auto b = [](int since) { return vscpu::SceneFlags(2, 13, 9999, since); };   // chapter 3: anchored on the boss bar
    CHECK(!b(-1).scriptTyping && !b(-1).sceneHold);
    CHECK(b(0).scriptTyping && b(0).sceneHold && b(2567).sceneHold && !b(2568).sceneHold && b(5000).scriptTyping);
    CHECK(!f(4, 1, 425).scriptTyping && f(4, 1, 426).scriptTyping && f(4, 3, 56).scriptTyping && !f(4, 2, 9999).scriptTyping);
    CHECK(!f(0, 0xE, 5000).scriptTyping && !f(4, 1, 9999).sceneHold);
}

int main() {
    sceneFlags();
    {   // SPECIAL is a wrong key on every owner (a Magician-owned word additionally resets all words in the stage glue)
        auto wrongKeys = [](bool magician) {
            uint32_t seed2 = 7;
            Driver dm(1, 1, [&]() { seed2 = seed2 * 1103515245u + 12345u; return (seed2 >> 16) & 0x7FFF; });
            std::vector<PromptView> pm(1);
            pm[0].serial = 5; pm[0].text = "MAGIC"; pm[0].par = 20; pm[0].selectedBy = 1; pm[0].ownerSpecial = magician;
            int wrong = 0;
            for (uint32_t f = 1; f < 20000; ++f) {
                Action a = dm.step(pm, f, false, true);
                if (a.type && a.type != pm[0].text[pm[0].progress]) ++wrong;
                else if (a.type && pm[0].progress + 1 < pm[0].text.size()) ++pm[0].progress;
            }
            return wrong;
        };
        CHECK(wrongKeys(true) > 0);
        CHECK(wrongKeys(false) > 0);
    }
    uint32_t seed = 99;
    auto rng = [&]() { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7FFF; };
    // Simulate a CPU typing a word: lock, then characters, progress advances as the stage would do.
    std::vector<PromptView> ps(2);
    ps[0] = {10, "HELLO", 0, -1, 60};
    ps[1] = {11, "A", 0, -1, 30};
    Driver d(0, 1, rng);
    uint32_t sel = 0; std::string typed; int locks = 0;
    for (uint32_t f = 1; f < 3000 && typed.size() < 5; ++f) {
        Action a = d.step(ps, f, false, true);
        if (a.select) { ++locks; sel = a.select; for (auto& p : ps) p.selectedBy = (p.serial == sel) ? 1 : (p.selectedBy == 1 ? -1 : p.selectedBy); }
        if (a.type) {
            for (auto& p : ps) if (p.selectedBy == 1) { typed += a.type; if (a.type == p.text[p.progress]) ++p.progress; }
        }
    }
    CHECK(locks >= 1);
    CHECK(sel == 10);                       // opponent 0 takes the first free word, no single-letter preference
    CHECK(ps[0].progress >= 3);
    CHECK(!d.step(ps, 5000, true, true).forceLives);   // paused
    CHECK(d.step(ps, 5001, false, true).forceLives);
    // Opponent 3 prefers the one-letter prompt
    Driver d3(3, 1, rng);
    std::vector<PromptView> q = {{1, "WORD", 2, 1, 60}, {2, "A", 0, -1, 30}};
    uint32_t got = 0;
    for (uint32_t f = 1; f < 3000 && !got; ++f) got = d3.step(q, f, false, true).select;
    CHECK(got == 2);
    // The lock takes the first lockable word in task order and types its first character at once
    {
        Driver dl(0, 1, rng);
        std::vector<PromptView> r = {{1, "SKIP", 0, -1, 60, false}, {2, "TAKE", 0, 0, 60, true}, {3, "ME", 0, -1, 60, true}};
        Action got{};
        for (uint32_t f = 1; f < 3000 && !got.select; ++f) got = dl.step(r, f, false, true);
        CHECK(got.select == 2 && got.type == 'T');   // the original does not skip a word the human holds (spec 4.8)
    }
    // gameRunning() (0x4AE410) is "a word exists": the WAIT counter restarts whenever the screen has no word, so words that live
    // 15 frames at a time never let THOMAS (P3 = 4, limit 50 frames) lock one (s100: the original CPU got 7 locks in 57 words)
    {
        Driver d4(4, 1, rng);
        int selects = 0;
        for (uint32_t f = 1; f < 20000; ++f) {
            std::vector<PromptView> r;
            if (f % 115 < 15) r.push_back({1, "WORD", 0, -1, 60, true});
            if (d4.step(r, f, false, true, {0, false, false, !r.empty()}).select) ++selects;
        }
        CHECK(selects == 0);
    }
    // Opponent 2 judges the next character against the original's UPPER-CASE key buffer: a lower-case word must not count as "non-letters"
    {
        Driver d2(2, 1, rng);
        std::vector<PromptView> r = {{1, "skippingskippingskippingskipping", 0, -1, 60, true}};
        int chars = 0;
        for (uint32_t f = 1; f < 400; ++f) {
            Action a = d2.step(r, f, false, true);
            if (a.select) r[0].selectedBy = 1;
            if (a.type) { ++chars; if (r[0].progress < r[0].text.size()) ++r[0].progress; }
        }
        CHECK(chars >= 20);   // about 40 with the fix, about 4 when lower-case letters count as non-letters
    }
    // s106: a word both slots hold. The brain must see the HUMAN's own count for it (the original rewrites prompt +0x99 from each slot's record,
    // so hn and own differ): THOMAS yields (retargets to a free word) when the human is more than 5 ahead on the SAME word, and never
    // steals a word the human already typed 3 characters of.
    {
        auto run = [&](size_t humanProg, size_t cpuProg, bool sameWord) {
            Driver d4(4, 1, rng);
            PromptView hw{1, "SALMONELLA", cpuProg, 1, 60, true}; hw.heldByHuman = true; hw.humanProgress = humanProg;
            PromptView fw{2, "FREEWORD", 0, -1, 60, true};
            PromptView ow{3, "OTHERWORD", 0, -1, 60, true};
            std::vector<PromptView> r;
            if (sameWord) { r = {hw, fw}; }                       // CPU (selectedBy 1) and human on word 1
            else { hw.selectedBy = 0; hw.progress = 0; r = {hw, ow}; ow.selectedBy = 1; r[1] = ow; }   // human on 1, CPU on 3
            int toFree = 0, toHuman = 0;
            for (uint32_t f = 1; f < 6000; ++f) {
                Action a = d4.step(r, f, false, true, {0, false, false, true});
                if (a.select == 2) ++toFree;
                if (a.select == 1) ++toHuman;
            }
            return std::pair<int, int>(toFree, toHuman);
        };
        CHECK(run(8, 1, true).first > 0);      // human 7 ahead on the same word: the CPU leaves it
        CHECK(run(4, 1, true).first == 0);     // only 3 ahead: stays
        CHECK(run(2, 0, false).second > 0);    // human has typed < 3 of a different word: the CPU takes it
        CHECK(run(6, 0, false).second == 0);   // human has typed 6: the CPU leaves it alone
    }
    std::printf(fails ? "FAILED\n" : "ok\n");
    return fails ? 1 : 0;
}
