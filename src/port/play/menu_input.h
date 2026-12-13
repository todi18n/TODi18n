#pragma once

#include <cstdint>

namespace play {

// Input of one frame for a keyboard-driven screen.
struct MenuInput {
    uint32_t pressed = 0;  // pad bits that went down this frame: 0x10 up, 0x20 down, 0x40 left, 0x80 right, 0x8 enter,
                           // 0x4 confirm, 0x2 back
    bool start = false;    // the start button went down (the original's resume)
    bool preview = false;
    int pageDelta = 0;     // previous / next page (Page Up / Page Down)
};

}  // namespace play
