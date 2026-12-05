// VS CPU mode: the computer opponent plays player slot 1 of the typing stage.
// The decisions come from vscpu::Driver (the original's brain, typing_vscpu_brain.h); this file only
// feeds it the live prompts and applies its action to slot 1's controller.
#include "world_internal.h"
#include "typing_vscpu_driver.h"
#include "world_nightshift.h"
#include <cstdio>
#include <cstdlib>

namespace game {

void World::Impl::VsCpuAddWord(int p, int base, int bonus) {
    vsCpuScoreOpen = true;
    AddScore(p, base + bonus);
    vsCpuScoreOpen = false;
    vsCpuBase[p] += base;
}

void World::Impl::VsCpuDamage(int p) {
    const int cost = std::min(100, vsCpuBase[p]);
    if (std::getenv("HOTD2_VSCPU_TRACE"))
        std::fprintf(stderr, "vscpu damage p=%d f%d cost=%d score=%d lives=%d\n", p, int(frame), cost, player[p].score, player[p].lives);
    if (cost <= 0) return;
    vsCpuScoreOpen = true;
    AddScore(p, -cost);
    vsCpuScoreOpen = false;
    vsCpuBase[p] -= cost;
}

// 0x4921D9 for game type 5: the higher score wins one life (cap [0xA0F6C0] = 5; at the cap the winner gets 300 points instead, 0x484BB0).
void World::Impl::VsCpuChapterEnd() {
    if (cfg.vsCpuOpponent < 0 || vsCpuOutcome != 0) return;
    const int human = player[0].score, cpu = player[1].score;
    if (human == cpu) { vsCpuOutcome = 3; return; }
    const int winner = human > cpu ? 0 : 1;
    vsCpuOutcome = winner == 0 ? 1 : 2;
    constexpr int kLifeCap = 5;
    if (player[winner].lives < kLifeCap) {
        ++player[winner].lives;
        player[winner].livesShown = player[winner].lives;
    } else {
        vsCpuScoreOpen = true;
        AddScore(winner, 300);
        vsCpuScoreOpen = false;
    }
    // 0x4A57C5: the chapter counts only if the human ends with strictly more lives (the winner's extra life above).
    const bool won = vscpu::humanWon(player[0].lives, player[1].lives);
    const bool isNew = won && TodVsCpuRecordWin(*this, cfg.vsCpuOpponent, cfg.eventMode + 1);
    if (std::getenv("HOTD2_VSCPU_TRACE"))
        std::fprintf(stderr, "vscpu result human=%d cpu=%d winner=%s lives %d/%d cleared=%d new=%d\n", human, cpu, winner == 0 ? "human" : "cpu",
                     int(player[0].lives), int(player[1].lives), int(won), int(isNew));
}

void World::Impl::VsCpuFrame() {
    if (cfg.vsCpuOpponent < 0 || !cfg.portTyping || gameMode != 6) return;
    constexpr int kCpu = 1;
    if (!vsCpu) {
        uint32_t seed = 0x5C9A3Du;
        vsCpu = std::make_unique<vscpu::Driver>(cfg.vsCpuOpponent, kCpu, [seed]() mutable {
            seed = seed * 1103515245u + 12345u;
            return seed >> 1;
        });
    }
    // The CPU takes its seat by itself: a start press on slot 1 while the slot is idle (as Enter does for a human P2).
    if (player[kCpu].state == 9 && subState == 2 && !paused && (frame % 30) == 0) {
        input[kCpu].pressed |= 8;
        inputEdge[kCpu] = true;
        return;
    }
    const bool running = player[kCpu].state == 5 && player[0].state == 5 && !typingResultsActive &&
                         !typingChallenge.inputBlocked && canShoot != 0 && !stageResults.shown;
    TypingModeController& human = TypingController(0);
    TypingModeController& cpu = TypingController(kCpu);
    std::vector<vscpu::PromptView> views;
    for (const TypingPrompt& p : cpu.prompts()) {
        vscpu::PromptView v;
        v.serial = p.serial;
        v.text = p.text;
        v.progress = p.progress;
        v.par = p.measure;
        v.ownerSpecial = (p.ownerFlags & 0x00200000u) != 0;
        v.lockable = cpu.canLock(p.serial);
        v.selectedBy = p.serial == cpu.selectedSerial() ? kCpu : p.serial == human.selectedSerial() ? 0 : -1;
        v.heldByHuman = p.serial == human.selectedSerial();
        if (v.heldByHuman)
            for (const TypingPrompt& hp : human.prompts())
                if (hp.serial == p.serial) { v.humanProgress = hp.progress; break; }
        views.push_back(std::move(v));
    }
    if (static const bool kills = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; kills) {
        static int startFrame = -1, lastScore = 0;
        if (running && startFrame < 0) startFrame = frame;
        if (startFrame >= 0 && player[kCpu].score != lastScore) {
            std::fprintf(stderr, "vscpu kill t=%.1fs score %d -> %d (%+d) human %d\n", double(frame - startFrame) / 60.0, lastScore, int(player[kCpu].score),
                         int(player[kCpu].score) - lastScore, int(player[0].score));
            lastScore = player[kCpu].score;
        }
    }
    if (static const bool stretchTrace = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; stretchTrace) {   // gameRunning() stretches, as refbox's poll_s100b.py
        static int start = -1;
        bool any = false;
        for (const auto& v : views) if (!v.text.empty() && v.progress < v.text.size()) any = true;
        static int eligible = 0;
        if (any && running) { ++eligible; if (frame % 600 == 0) std::fprintf(stderr, "vscpu eligible %d frames\n", eligible); }
        if (any && start < 0) start = int(frame);
        if (!any && start >= 0) { std::fprintf(stderr, "vscpu stretch %d frames (ended f%d, running=%d, eligible so far %d)\n", int(frame) - start, int(frame), int(running), eligible); start = -1; }
    }
    {   // The original sets slot flag 0x20 only when the stage controller ends the whole scene (spec: STATE-A377C8 s105); the port's
        // TypingSceneClear also fires after mid-scene waves (ch 2 scene 14: clear at +200, 7000 more frames of play), which froze the
        // CPU for the rest of the scene and let lives run out. A prompt that appears after the clear means the scene goes on.
        static size_t lastViews = 0;
        if (vsCpuSceneCleared && views.size() > lastViews) vsCpuSceneCleared = false;
        lastViews = views.size();
    }
    if (runner->scene != vsCpuScene) {
        vsCpuScene = runner->scene;
        vsCpuSceneCleared = false;
        vsCpuSceneStart = int(frame);
        if (std::getenv("HOTD2_VSCPU_TRACE")) std::fprintf(stderr, "vscpu scene %d (chapter %d) f%d\n", vsCpuScene, cfg.eventMode, int(frame));
    }
    const vscpu::SceneContext sc = vscpu::SceneFlags(cfg.eventMode, vsCpuScene, int(frame) - vsCpuSceneStart,
                                                          vsCpuBossBarFrame < 0 ? -1 : int(frame) - vsCpuBossBarFrame);
    if (static const bool flagTrace = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; flagTrace) {
        static bool lastScript = false, lastHold = false;
        if (sc.scriptTyping != lastScript || sc.sceneHold != lastHold)
            std::fprintf(stderr, "vscpu flags f%d chapter %d script=%d hold=%d\n", int(frame), cfg.eventMode, int(sc.scriptTyping), int(sc.sceneHold));
        lastScript = sc.scriptTyping; lastHold = sc.sceneHold;
    }
    // [0xA377C8] == 1 (camera mode 1 = a scripted event, ops 0x31/0x32): the brain resets its WAIT counter and returns (0x4A5E40).
    const bool sceneState1 = runner->camera.modeCur == 1;
    if (sceneState1) vsCpuSceneCleared = false;   // the next scene's controller exists again (flag 0x20 cleared at creation, 0x4B2AAF)
    if (static const bool stateTrace = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; stateTrace) {   // same fields as refbox-tools/poll_s104.py
        static int lastMode = -1, lastSub = -1, lastWord = -1;
        const int word = (human.hasWord() || cpu.hasWord()) ? 1 : 0;
        if (runner->camera.modeCur != lastMode || runner->camera.subCur != lastSub || word != lastWord)
            std::fprintf(stderr, "vscpu state f%d state=%d sub=%d word=%d\n", int(frame), runner->camera.modeCur, runner->camera.subCur, word);
        lastMode = runner->camera.modeCur; lastSub = runner->camera.subCur; lastWord = word;
    }
    const vscpu::Action a = vsCpu->step(views, uint32_t(frame), paused || sceneState1, running, {cfg.eventMode, sc.scriptTyping, sc.sceneHold, human.hasWord() || cpu.hasWord(), vsCpuSceneCleared});
    if (static const bool trace = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; trace && (frame % 60 == 0 || a.select || a.type))
        std::fprintf(stderr, "vscpu f%d running=%d views=%zu select=%u type=%d canShoot=%d res=%d blocked=%d\n", frame, int(running), views.size(),
                     a.select, int(a.type), int(canShoot), int(typingResultsActive), int(typingChallenge.inputBlocked));
    if (a.forceLives) {
        player[0].lives = player[kCpu].lives = 3;   // unlimited lives (0x4A5E82)
        player[0].livesShown = player[kCpu].livesShown = 3;
    }
    static const bool idle = std::getenv("HOTD2_VSCPU_IDLE") != nullptr;   // debug: CPU never selects or types
    if (a.select && !idle) {
        // The original lets both slots hold one word (0x4B32D0 checks nothing in game type 6, spec 4.8, measured on refbox 2026-11-23:
        // human and CPU target the same prompt for a few frames); the first to finish scores and retires it for the other.
        if (cpu.selectedSerial() != a.select) {
            const bool shared = human.selectedSerial() == a.select;
            const bool ok = cpu.selectSerial(a.select);
            if (std::getenv("HOTD2_VSCPU_TRACE")) {
                std::string word; bool flagged = false;
                for (const auto& v : views) if (v.serial == a.select) { word = v.text; flagged = v.ownerSpecial; }
                std::fprintf(stderr, "vscpu select f%d '%s' ok=%d shared=%d flagged=%d\n", frame, word.c_str(), int(ok), int(shared), int(flagged));
            }
        }
    }
    if (static const bool sp = std::getenv("HOTD2_VSCPU_TRACE") != nullptr; sp) {   // SPECIAL = the CPU's deliberate wrong key; show its effect for 3 frames
        static int watch = 0;
        if (a.special) {
            bool flagged = false; for (const auto& v : views) if (v.selectedBy == kCpu) flagged = v.ownerSpecial;
            std::fprintf(stderr, "vscpu SPECIAL f%d flagged=%d cpuStreak=%u cpuErrors=%llu prompts cpu=%zu human=%zu\n", int(frame), int(flagged),
                         unsigned(cpu.stats().perfectStreak), (unsigned long long)cpu.stats().errors, cpu.prompts().size(), human.prompts().size());
            watch = 3;
        } else if (watch > 0) {
            --watch;
            std::fprintf(stderr, "vscpu   after f%d cpuStreak=%u cpuErrors=%llu prompts cpu=%zu human=%zu\n", int(frame),
                         unsigned(cpu.stats().perfectStreak), (unsigned long long)cpu.stats().errors, cpu.prompts().size(), human.prompts().size());
        }
    }
    if (a.type && !idle) {
        constexpr size_t kMaxQueued = 256;
        if (typingCharacters2.size() < kMaxQueued) typingCharacters2.push_back(a.type);   // slot 1's queue while slot 0 is current
    }
}

}  // namespace game
