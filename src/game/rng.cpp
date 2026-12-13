#include "rng.h"

namespace game {

uint32_t CrtRand::Advance(uint32_t state, uint64_t n) {
    // Compose the affine map x -> a*x + c with itself (square-and-multiply), all mod 2^32.
    uint32_t a = 1, c = 0;           // accumulated map
    uint32_t ma = kMul, mc = kAdd;   // current power of the step map
    while (n) {
        if (n & 1) {
            a = a * ma;
            c = c * ma + mc;
        }
        mc = mc * ma + mc;
        ma = ma * ma;
        n >>= 1;
    }
    return a * state + c;
}

// 0x00413280
bool GameIsDemoMode(int mode, int subMode) {
    switch (mode) {
    case 5:
    case 9:
    case 10:
    case 11:
        return true;
    case 6:
        return subMode == 8;
    default:
        return false;
    }
}

}  // namespace game
