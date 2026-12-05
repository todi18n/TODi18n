// logic_bench <game dir> [frames] [stage] : headless timing of the game logic only (no renderer, no SDL), for sizing
// ports to slow CPUs (docs/RASPBERRY-PI-1-PORT.md). Phase 1: boot to the title and the attract demo. Phase 2: a
// stage started like game mode 6. Prints ms/frame (mean and worst) and the peak resident set.
#include "game/world.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <algorithm>
#include <vector>
#include <sys/resource.h>

using Clock = std::chrono::steady_clock;
static long PeakKb() { rusage r{}; getrusage(RUSAGE_SELF, &r); return r.ru_maxrss; }

static void Run(const char* label, game::World& w, int frames) {
    double total = 0, worst = 0;
    std::vector<double> all;
    for (int f = 0; f < frames; ++f) {
        auto t0 = Clock::now();
        w.Step();
        double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        all.push_back(ms); total += ms; worst = std::max(worst, ms);
    }
    std::sort(all.begin(), all.end());
    auto pct = [&](double q) { return all[size_t(q * (all.size() - 1))]; };
    std::printf("%-14s %5d frames  mean %.3f  p50 %.3f  p95 %.3f  p99 %.3f  worst %.2f ms  peak RSS %ld MB\n", label, frames,
                total / frames, pct(0.5), pct(0.95), pct(0.99), worst, PeakKb() / 1024);
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: logic_bench <game dir> [frames] [event mode]\n"); return 2; }
    const int frames = argc > 2 ? std::atoi(argv[2]) : 600;
    const int stage = argc > 3 ? std::atoi(argv[3]) : 0;
    std::string err;
    {
        game::World w;
        if (!w.Load(argv[1], 0, &err)) { std::fprintf(stderr, "load: %s\n", err.c_str()); return 1; }
        std::printf("loaded, peak RSS %ld MB\n", PeakKb() / 1024);
        game::WorldConfig boot;
        boot.gameOver = true;
        boot.portStartTypingHome = false;
        w.Boot(boot);
        Run("boot/attract", w, frames);
    }
    {
        game::World w;
        if (!w.Load(argv[1], stage, &err)) { std::fprintf(stderr, "load: %s\n", err.c_str()); return 1; }
        game::WorldConfig cfg;
        cfg.eventMode = stage;
        cfg.gameMode = 5;  // the attract demo plays the stage without input
        cfg.demoIndex = 0;
        if (!w.StartStage(cfg, &err)) { std::fprintf(stderr, "stage: %s\n", err.c_str()); return 1; }
        Run("stage demo", w, frames);
    }
    return 0;
}
