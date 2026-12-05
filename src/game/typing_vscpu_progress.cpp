#include "game/typing_vscpu_progress.h"

namespace vscpu {
namespace {
int PopCount(unsigned v) { int n = 0; for (; v; v &= v - 1) ++n; return n; }
}

bool Progress::recordWin(int opp, int chapter) {
    if (opp < 0 || opp >= kOpponents || chapter < 1 || chapter > 6) return false;
    const uint8_t bit = uint8_t(1u << (chapter - 1));
    const bool isNew = (bits[opp] & bit) == 0;
    bits[opp] |= bit;
    return isNew;
}

bool Progress::cleared(int opp, int chapter) const {
    if (opp < 0 || opp >= kOpponents || chapter < 1 || chapter > 6) return false;
    return (bits[opp] >> (chapter - 1)) & 1;
}

int Progress::wins(int opp) const {
    return opp < 0 || opp >= kOpponents ? 0 : PopCount(bits[opp] & kChapterBits);
}

int Progress::unlocked() const {
    int n = 1;
    for (int i = 0; i < kOpponents - 1; ++i) n += wins(i) >= kWinsToOpenNext;
    return n;
}

}  // namespace vscpu
