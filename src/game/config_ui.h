#pragma once
// Widgets of the Configuration Mode screens, drawn on the tutorial laptop's screen in the look of the original's lesson menus
// (measured on the original, 640x480): green (33, 255, 0) 1 px boxes, the selected row filled green with black text, the title on
// a bar of darker green (25, 190, 0) that fades out over 16 px at both ends, narrow sans text (lang/ui.atlas).
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace game {
struct WorldHud;

// A list with a cursor that shows `visible` rows at a time and scrolls to keep the cursor in view. Pure logic.
struct ScrollList {
    int count = 0, visible = 5, cursor = 0, offset = 0;

    void SetCount(int n) { count = std::max(0, n); cursor = std::clamp(cursor, 0, std::max(0, count - 1)); Reveal(); }
    // Moves the cursor by `delta` rows; at the ends it wraps when `wrap` (else stops). Returns whether the cursor moved.
    bool Move(int delta, bool wrap = false) {
        if (count == 0 || delta == 0) return false;
        int next = cursor + delta;
        if (wrap) next = ((next % count) + count) % count; else next = std::clamp(next, 0, count - 1);
        const bool moved = next != cursor;
        cursor = next; Reveal();
        return moved;
    }
    bool Page(int pages) { return Move(pages * visible); }  // Page Up / Page Down
    void Home() { cursor = 0; Reveal(); }
    void End() { cursor = std::max(0, count - 1); Reveal(); }
    // The window follows the cursor and never shows empty rows below the last entry when entries above could fill them.
    void Reveal() {
        if (cursor < offset) offset = cursor;
        if (cursor >= offset + visible) offset = cursor - visible + 1;
        offset = std::clamp(offset, 0, std::max(0, count - visible));
    }
    bool MoreAbove() const { return offset > 0; }
    bool MoreBelow() const { return offset + visible < count; }
};

namespace ui {
constexpr uint32_t kGreen = 0xFF21FF00u, kBarGreen = 0xFF19BE00u, kBlack = 0xFF000000u;
}  // namespace ui
}  // namespace game
