#include <cstdio>
#include <cstdlib>
#include "render/prefetch_plan.h"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main() {
    using port::PrefetchPlan;
    PrefetchPlan p;
    const auto A = PrefetchPlan::MakeKey(4, 0), B = PrefetchPlan::MakeKey(6, 1, {0, 3});
    p.Observe(A, "a.bin", 0);
    p.Observe(A, "common.bin", 3);
    p.Observe(B, "b.bin", 2);
    p.Observe(B, "common.bin", 5);
    p.Observe(B, "late.bin", 1000);   // too late in the scene: not learned
    CHECK(p.Enter(-1, A).empty());
    CHECK(p.Enter(A, B).empty());     // A->B seen once
    CHECK(p.Enter(B, A).empty());
    auto got = p.Enter(A, B);         // B again: its successors are not known yet
    CHECK(got.empty());
    got = p.Enter(B, A);              // A->B seen twice by now: entering A predicts B's files minus A's own
    CHECK(got.size() == 1 && got[0] == "b.bin");
    const std::string path = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/prefetch_plan_test.txt";
    CHECK(p.Save(path));
    PrefetchPlan q;
    CHECK(q.Load(path));
    got = q.Enter(B, A);
    CHECK(got.size() == 1 && got[0] == "b.bin");
    std::remove(path.c_str());
    std::puts("ok");
    return 0;
}
