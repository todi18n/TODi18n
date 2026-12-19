#include "game/config_ui_draw.h"
#include "game/config_ui_text.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "game/typing_language.h"
#include "game/typing_dictionary.h"
#include "game/typing_names.h"
#include "game/config_ui_layout.h"
#include "game/key_hints.h"

namespace game::ui {
void Text(World::Impl& w, float x, float baseline, std::string_view text, float size, uint32_t argb, bool bold, bool italic) {
    if (!TypingUiAtlas()) return;
    for (const auto& p : Layout(text, bold, italic)) {
        const auto* atlas = AtlasOf(p);
        if (!atlas || p.glyph < 0) continue;
        const float scale = size / float(atlas->fontSize);
        const float gw = float(atlas->rects[size_t(p.glyph)].w) * scale;
        if (p.cp != ' ') {
            WorldHud::GlyphDraw d{};
            d.glyph = p.glyph; d.x = x; d.y = baseline - float(atlas->baseline) * scale; d.w = gw; d.h = float(atlas->boxHeight) * scale;
            d.color = argb; d.ui = !p.names && !p.language; d.names = p.names; d.front = true;
            w.hud.glyphs.push_back(d);
        }
        x += Advance(*atlas, p, scale, italic);
    }
}

void TextCentered(World::Impl& w, float cx, float baseline, std::string_view text, float size, uint32_t argb, bool bold, bool italic) {
    Text(w, cx - TextWidth(text, size, bold, italic) * .5f, baseline, text, size, argb, bold, italic);
}

void DrumLabel(World::Impl& w, std::string_view text, float angle, float scale, float light) {
    const auto* atlas = TypingUiAtlas();
    const float facing = std::cos(angle);
    if (!atlas || facing <= 0.05f) return;   // on the back of the drum
    const float size = 19.f * scale, vs = facing;
    const float centreY = 391.f + 43.f * scale * std::sin(angle);
    const float s = size / float(atlas->fontSize);
    float width = 0;
    std::vector<std::pair<int, char32_t>> glyphs;
    for (size_t i = 0; i < text.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(text, i, cp);
        if (!n) { ++i; continue; }
        i += n;
        int g = TypingUiSerifGlyph(cp);
        if (g < 0) g = TypingUiSerifGlyph('?');
        if (g < 0) continue;
        glyphs.push_back({g, cp});
        width += float(atlas->rects[size_t(g)].w) * s;
    }
    const float grey = std::clamp(light, 0.f, 1.f);
    const uint32_t g8 = uint32_t(grey * 255.f);
    for (int pass = 0; pass < 2; ++pass) {   // shadow, then the text
        float x = 320.f - width * .5f + (pass == 0 ? 1.5f : 0.f);
        const float base = centreY + .33f * size * vs + (pass == 0 ? 1.5f : 0.f);
        for (const auto& [g, cp] : glyphs) {
            const float gw = float(atlas->rects[size_t(g)].w) * s;
            if (cp != ' ') {
                WorldHud::GlyphDraw d{};
                d.glyph = g; d.x = x; d.y = base - float(atlas->baseline) * s * vs; d.w = gw; d.h = float(atlas->boxHeight) * s * vs;
                d.color = pass == 0 ? (uint32_t(grey * 200.f) << 24) : (0xFF000000u | (g8 << 16) | (g8 << 8) | g8);
                d.ui = true;
                w.hud.glyphs.push_back(d);
            }
            x += gw;
        }
    }
}

// A menu title in the look of the original film-strip screens ("DRILL MODE"): white serif capitals with a dark shadow.
void Title(World::Impl& w, float cx, float baseline, std::string_view text, float size) {
    const auto* atlas = TypingUiAtlas();
    if (!atlas) return;
    const float s = size / float(atlas->fontSize);
    float width = 0;
    std::vector<std::pair<int, char32_t>> glyphs;
    for (size_t i = 0; i < text.size();) {
        char32_t cp = 0;
        const size_t n = NameDecode(text, i, cp);
        if (!n) { ++i; continue; }
        i += n;
        if (cp < 0x80) cp = char32_t(std::toupper(int(cp)));
        int g = TypingUiSerifGlyph(cp);
        if (g < 0) g = TypingUiSerifGlyph('?');
        if (g < 0) continue;
        glyphs.push_back({g, cp});
        width += float(atlas->rects[size_t(g)].w) * s;
    }
    for (int pass = 0; pass < 2; ++pass) {   // shadow, then the letters
        float x = cx - width * .5f + (pass == 0 ? 2.f : 0.f);
        const float base = baseline + (pass == 0 ? 2.f : 0.f);
        for (const auto& [g, cp] : glyphs) {
            const float gw = float(atlas->rects[size_t(g)].w) * s;
            if (cp != ' ') {
                WorldHud::GlyphDraw d{};
                d.glyph = g; d.x = x; d.y = base - float(atlas->baseline) * s; d.w = gw; d.h = float(atlas->boxHeight) * s;
                d.color = pass == 0 ? 0xC0000000u : 0xFFF0F0F0u;
                d.ui = true; d.front = true;
                w.hud.glyphs.push_back(d);
            }
            x += gw;
        }
    }
}

void StripSelectorName(World::Impl& w, std::string_view text) {
    std::string name(text);
    for (char& ch : name) if (static_cast<unsigned char>(ch) < 0x80) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    float size = 32.f;
    const float width = TextWidth(name, size, true);
    if (width > 128.f) size *= 128.f / width;
    const float baseline = 109.f - (32.f - size) * .35f;
    TextCentered(w, 323, baseline + 2, name, size, 0xE0000000u, true);
    TextCentered(w, 321, baseline, name, size, 0xFFFFFF00u, true);
}

void StripCaption(World::Impl& w, std::string_view text) {
    constexpr float kSize = 24, kLine = 28, kCentreX = 407, kCentreY = 358;
    const auto lines = Wrap(text, kSize, 400, true, true);
    float y = kCentreY - float(lines.size() - 1) * kLine * .5f + kSize * .65f * .5f;
    for (const auto& line : lines) { TextCentered(w, kCentreX, y, line, kSize, 0xFFFFFFFFu, true, true); y += kLine; }
}

void Fill(World::Impl& w, float x0, float y0, float x1, float y1, uint32_t argb) { w.hud.rects.push_back({x0, y0, x1, y1, argb}); }

void Outline(World::Impl& w, float x0, float y0, float x1, float y1, uint32_t argb) {
    Fill(w, x0, y0, x1, y0 + 1, argb); Fill(w, x0, y1 - 1, x1, y1, argb);
    Fill(w, x0, y0 + 1, x0 + 1, y1 - 1, argb); Fill(w, x1 - 1, y0 + 1, x1, y1 - 1, argb);
}

void Paragraph(World::Impl& w, float cx, float cy, std::string_view text, float size, float width, float height, uint32_t argb, bool centered) {
    std::vector<ParaLine> lines;
    for (;; size = std::max(8.f, size - 1.f)) {   // shrink until the block fits (a language's text is usually longer than English)
        lines = LayoutParagraph(text, size, width);
        if (size <= 8.f || float(lines.size()) * size * 1.45f <= height) break;
    }
    const float pitch = size * 1.45f;
    float block = 0;
    for (const auto& l : lines) block = std::max(block, l.width);
    const float left = cx - block * .5f;
    float baseline = cy - float(lines.size()) * pitch * .5f + pitch * .5f + size * .33f;
    const uint32_t shadow = (argb & 0xFF000000u) | 0x00107000u;
    for (const auto& l : lines) {
        const float indent = centered ? (block - l.width) * .5f : 0.f;
        for (const auto& p : l.parts) {
            if (!p.cap) { Text(w, left + indent + p.x, baseline, p.text, size, argb, false); continue; }
            const float x0 = left + indent + p.x, y1 = baseline + size * .3f, y0 = y1 - p.width;
            Outline(w, x0 + 2, y0 + 2, x0 + p.width + 2, y1 + 2, shadow);
            Fill(w, x0 + 1, y0 + 1, x0 + p.width - 1, y1 - 1, argb & 0xFF000000u);
            Outline(w, x0, y0, x0 + p.width, y1, argb);
            TextCentered(w, x0 + p.width * .5f, y1 - p.width * .5f + size * .33f, p.text, size, argb, true);
        }
        baseline += pitch;
    }
}

void TitleBar(World::Impl& w, std::string_view text) {
    constexpr float kLeft = 250, kRight = 502, kTop = 58, kBottom = 79, kFade = 16;
    // measured ramp of the original: 0 49 89 142 182 190 (green channel) over the first 16 px
    for (int i = 0; i < int(kFade); i += 2) {
        const float t = float(i + 1) / kFade;                    // 0..1 across the fade
        const uint32_t g = uint32_t(190.f * (t < 1 ? t * (2 - t) : 1));  // quick rise, soft end
        const uint32_t r = g / 8, color = 0xFF000000u | (r << 16) | (g << 8);
        Fill(w, kLeft + float(i), kTop, kLeft + float(i) + 2, kBottom, color);
        Fill(w, kRight - float(i) - 2, kTop, kRight - float(i), kBottom, color);
    }
    Fill(w, kLeft + kFade, kTop, kRight - kFade, kBottom, kBarGreen);
    // The panel's title line (y 80..81, drawn by the lesson box as a sprite) must stay in front of the bar: draw it again after the bar.
    Fill(w, 186, 80, 570, 82, kGreen);
    const float width = TextWidth(text, 19, true), room = kRight - kLeft - 2 * kFade;   // a long title shrinks to fit the bar
    const float size = width > room ? std::max(10.f, 19.f * room / width) : 19.f;
    TextCentered(w, (kLeft + kRight) * .5f, 75 - (19.f - size) * .3f, text, size, kBlack);
}

constexpr uint32_t kAmber = 0xFFFFD040u;   // the warning colour: a row that still is the English text

void List(World::Impl& w, const ScrollList& list, const std::vector<std::string>& items, const std::vector<std::string>& tags, const std::vector<bool>& untranslated) {
    constexpr float kLeft = kRowLeft, kRight = kRowRight, kTop = 94, kRow = 22, kPitch = 32;
    for (int i = 0; i < list.visible; ++i) {
        const int index = list.offset + i;
        if (index >= int(items.size())) break;
        const float y = kTop + kPitch * float(i);
        const bool selected = index == list.cursor;
        const bool english = size_t(index) < untranslated.size() && untranslated[size_t(index)];
        const uint32_t color = english ? kAmber : kGreen;
        if (selected) Fill(w, kLeft, y, kRight, y + kRow, color); else Outline(w, kLeft, y, kRight, y + kRow, color);
        const auto row = PlanListRow(items[size_t(index)], size_t(index) < tags.size() ? std::string_view(tags[size_t(index)]) : std::string_view(), y + 16.5f);
        Text(w, row.title.x, row.title.baseline, row.title.text, row.title.size, selected ? kBlack : color);
        if (row.hasTag) Text(w, row.tag.x, row.tag.baseline, row.tag.text, row.tag.size, selected ? kBlack : color);
    }
    if (list.count > list.visible) {   // scroll indicators: a bar at the panel's right edge with a thumb, arrows when more is hidden
        constexpr float kBarX = 548, kBarTop = 94, kBarBottom = 243;
        Fill(w, kBarX + 2, kBarTop, kBarX + 3, kBarBottom, 0xFF106000u);
        const float span = kBarBottom - kBarTop;
        const float thumb = std::max(10.f, span * float(list.visible) / float(list.count));
        const float top = kBarTop + (span - thumb) * (list.count > list.visible ? float(list.offset) / float(list.count - list.visible) : 0.f);
        Fill(w, kBarX, top, kBarX + 5, top + thumb, kGreen);
        auto arrow = [&](float cy, int dir) {   // 7 px wide triangle
            for (int k = 0; k < 4; ++k) { const float half = float(dir > 0 ? k : 3 - k); Fill(w, 543 - half, cy + float(k), 544 + half, cy + float(k) + 1, kGreen); }
        };
        if (list.MoreAbove()) arrow(84, 1);
        if (list.MoreBelow()) arrow(250, -1);
    }
}

namespace {
// The keycaps of the original's key help are baked into the lesson sprites (128x64, "com" file): 0xDA1 holds SELECT with the up / down
// caps (texels x 58..88 / 88..119, y 36..64) and OK with the Enter cap (x 58..119, y 0..28). There is no Esc / D / R sprite, so any other
// key is the Enter cap's frame cut in three (left end, a 2 px text-free slice stretched, right end) with the key name drawn inside.
constexpr int kHelpSprite = 0xDA1;
constexpr float kCapHeight = 28.f;

// A sub-rectangle (texels) of the help sprite at screen (x, y) (top-left), stretched to dw x kCapHeight.
void CapPiece(World::Impl& w, float tx0, float ty0, float tx1, float ty1, float x, float y, float dw) {
    w.TypingSprite(kHelpSprite, x + dw * .5f, y + (ty1 - ty0) * .5f, 1.f, 1000.f, 0xA, 0x0049E970);
    if (w.hudSprites.empty()) return;
    auto& s = w.hudSprites.back();
    s.atlas = true;
    s.uv[0] = tx0 / 128.f; s.uv[1] = ty0 / 64.f; s.uv[2] = tx1 / 128.f; s.uv[3] = ty1 / 64.f;
    s.sx = dw / 128.f; s.sy = (ty1 - ty0) / 64.f;
}

// The cap's top line is the first row of the help sprite: the Pi's GPU leaves that row out of the stretched middle slice, so it is drawn as a
// rectangle (the same green; where the sprite does draw it, it lands on the same pixels).
void CapTopLine(World::Impl& w, float x, float y, float width) { Fill(w, x + 3, y, x + width - 6, y + 1, kGreen); }

// Enter and Esc (and "BkspWide", the Backspace icon on a wide cap) are two keycap widths wide (a plain cap is 34 px, the gap between caps 2 px); their icon / word is centred on the cap
constexpr float kWideCap = 2 * 34.f + 2;

// One keycap with its top-left corner at (x, y); returns its right edge.
float KeyCap(World::Impl& w, float x, float y, const std::string& name) {
    if (name == "Up") { CapPiece(w, 58, 36, 88, 64, x, y, 30); return x + 30; }
    if (name == "Down") { CapPiece(w, 88, 36, 119, 64, x, y, 31); return x + 31; }
    // Enter, Left, Right and Backspace carry an icon (lang/flags/key-*.png, Bootstrap Icons rasterised offline) instead of a word
    const char* icon = name == "Enter" ? "key-enter" : name == "Left" ? "key-left" : name == "Right" ? "key-right" : name == "Bksp" || name == "BkspWide" ? "key-backspace" : nullptr;
    if (icon) {
        const float width = name == "Enter" || name == "BkspWide" ? kWideCap : 34.f, side = 22.f;
        CapPiece(w, 58, 0, 64, 28, x, y, 6);
        CapPiece(w, 64, 0, 66, 28, x + 6, y, width - 6 - 8);
        CapPiece(w, 111, 0, 119, 28, x + width - 8, y, 8);
        CapTopLine(w, x, y, width);
        // The Enter arrow's tall stem lifts its bounding box, but the eye centres on the arrow head and its bar: those sit 2 px above the
        // Esc word's middle when the box is centred like the other icons, so this icon is raised by 2 px.
        const float lift = name == "Enter" ? 2.f : 0.f;
        w.hud.icons.push_back({icon, x + (width - side) * .5f - 1, y + (kCapHeight - side) * .5f + 1 - lift, side, side, kGreen});
        return x + width;
    }
    const float width = name == kEscapeName ? kWideCap : std::max(34.f, TextWidth(name, 15) + 30);
    CapPiece(w, 58, 0, 64, 28, x, y, 6);
    CapPiece(w, 64, 0, 66, 28, x + 6, y, width - 6 - 8);
    CapPiece(w, 111, 0, 119, 28, x + width - 8, y, 8);
    CapTopLine(w, x, y, width);
    TextCentered(w, x + width * .5f - 1, y + 19, name, 15, kGreen);
    return x + width;
}
}  // namespace

void KeyHelp(World::Impl& w, float y, std::string_view action, std::initializer_list<const char*> keys) {
    // The label has the room left of the caps (x 40..100, the laptop screen starts at x 37): one line at 15 px, else shrunk (down to 12), else two lines (13..10 px; wrapped at spaces,
    // hyphens and soft hyphens, see HelpWrap), the pair centred on the caps.
    constexpr float kRight = 100, kRoom = 60;
    struct Try { float size; size_t lines; };
    static constexpr Try tries[] = {{15, 1}, {13, 1}, {12, 1}, {13, 2}, {12, 2}, {11, 2}, {10, 2}};
    std::vector<std::string> lines;
    float size = 10;
    for (const auto& t : tries) {
        lines = HelpWrap(action, t.size, kRoom);
        size = t.size;
        float widest = 0;
        for (const auto& l : lines) widest = std::max(widest, TextWidth(l, t.size, true));
        if (lines.size() <= t.lines && widest <= kRoom) break;
    }
    if (lines.size() == 1 && size == 15) Text(w, kRight - TextWidth(lines[0], 15, true), y + 19, lines[0], 15, kGreen);
    else {
        const float pitch = size * 1.1f;
        float baseline = y + 14 - pitch * float(lines.size() - 1) * .5f + size * .33f;
        for (const auto& l : lines) { Text(w, kRight - TextWidth(l, size, true), baseline, l, size, kGreen); baseline += pitch; }
    }
    float x = 106;
    for (const char* key : keys) x = KeyCap(w, x, y, key) + 2;
}

void Editor(World::Impl& w, const EditorView& view, std::string_view languageName) {
    // left panel: the language, then the key help with the colons in one column
    Text(w, 58, 74, languageName, 20, kGreen);
    float y = 100;
    for (const auto& h : view.help) {
        Text(w, 100 - TextWidth(h.action, 15, true), y + 19, h.action, 15, kGreen);
        float x = 106;
        for (const auto& key : h.keys) x = KeyCap(w, x, y, key) + 2;
        y += 36;
    }
    if (!view.info.empty() && view.warning.empty()) {   // (a quiz problem needs the room more)
        y += 8;
        for (const auto& line : view.info)
            for (const auto& part : Wrap(line, 14, 120, false)) { Text(w, 58, y + 12, part, 14, line.rfind("EN", 0) == 0 || line.rfind("Yellow", 0) == 0 ? kAmber : kGreen, false); y += 16; }
    }
    if (!view.warning.empty()) {
        y += 14;
        for (const auto& part : Wrap(view.warning, 15, 120, false)) { Text(w, 58, y, part, 15, 0xFFFFD040u); y += 18; }
    }
    // right panel
    TitleBar(w, view.title);
    if (view.isList) {
        ScrollList list = view.list;
        List(w, list, view.items, view.tags, view.untranslated);
    } else if (view.state == EditorState::Confirm) {
        for (const auto& l : PlanConfirm(view)) Text(w, l.x, l.baseline, l.text, l.size, l.highlight ? 0xFFFFFFFFu : kGreen, l.bold);
        ScrollList buttons;
        buttons.count = 2; buttons.visible = 2; buttons.cursor = view.button;
        // the two buttons sit at the bottom of the panel, below the text
        const float top = kConfirmButtonsTop, left = 272, right = 481;
        for (int i = 0; i < 2; ++i) {
            const float by = top + float(i) * 26;
            if (i == view.button) Fill(w, left, by, right, by + 22, kGreen); else Outline(w, left, by, right, by + 22, kGreen);
            TextCentered(w, (left + right) * .5f, by + 16.5f, view.buttons[size_t(i)], 19, i == view.button ? kBlack : kGreen);
        }
        (void)buttons;
    } else if (view.state == EditorState::Symbols && !view.grid.cells.empty()) {
        // the symbol picker: the typed symbols on top, the grid of the atlas below, a page counter at the right
        const auto& g = view.grid;
        Text(w, 206, 100, view.lines.empty() ? std::string() : view.lines.front(), 15, kGreen, false);
        Text(w, 206, 118, view.lines.size() > 1 ? view.lines[1] : std::string(), 15, kGreen, false);
        Fill(w, 206, 150, 550, 151, kBarGreen);
        Text(w, 206, 146, view.typed + ((w.frame / 20) % 2 == 0 ? "_" : " "), 22, 0xFFFFFFFFu, true);
        const float cw = 344.f / float(g.cols), ch = 26.f, top = 158.f;
        for (size_t i = 0; i < g.cells.size(); ++i) {
            const float x = 206.f + float(int(i) % g.cols) * cw, y = top + float(int(i) / g.cols) * ch;
            const bool on = int(i) == g.cursor;
            if (on) Fill(w, x, y, x + cw - 1, y + ch - 2, kGreen);
            const bool ok = i == 0 && g.firstRow == 0;
            TextCentered(w, x + cw * .5f, y + (ok ? 17.f : 19.f), g.cells[i], ok ? 13.f : 19.f, on ? kBlack : kGreen, !ok);
        }
        const int row = g.firstRow + g.cursor / g.cols + 1;
        TextCentered(w, 520, 252, std::to_string(row) + " / " + std::to_string(g.totalRows), 13, kGreen, false);
    } else {
        float line = 116;
        for (size_t i = 0; i < view.lines.size(); ++i) {
            const bool big = view.state == EditorState::EntryView && i + 1 == view.lines.size();
            for (const auto& part : Wrap(view.lines[i], big ? 24.f : 17.f, 350, big)) {
                TextCentered(w, 378, line, part, big ? 24.f : 17.f, kGreen, big);
                line += big ? 28.f : 20.f;
            }
            line += 8;
        }
        if (view.state == EditorState::Editing || view.state == EditorState::Symbols) {
            Fill(w, 206, 160, 550, 161, kBarGreen);
            const std::string shown = view.typed + ((w.frame / 20) % 2 == 0 ? "_" : " ");
            float ty = 188;
            for (const auto& part : Wrap(shown, 22, 340, true)) { Text(w, 206, ty, part, 22, 0xFFFFFFFFu, true); ty += 26; }
        }
    }
    for (const auto& l : PlanNotice(view.message)) TextCentered(w, l.x, l.baseline, l.text, l.size, kGreen, l.bold);
}
}  // namespace game::ui
