#include "game/config_ui_text.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "game/typing_language.h"
#include "game/typing_dictionary.h"
#include "game/typing_names.h"

namespace game::ui {
// Italic glyphs of the ui atlas have a box this many atlas px wider than their advance (tools/build_ui_atlas.py ITALIC_OVERHANG).
namespace {
constexpr float kItalicOverhang = 3.f;
}
float Advance(const TypingGlyphAtlas& atlas, const Piece& p, float scale, bool italic) {
    const float w = float(atlas.rects[size_t(p.glyph)].w);
    return (italic && !p.names && !p.language ? w - kItalicOverhang : w) * scale;
}

const TypingGlyphAtlas* AtlasOf(const Piece& p) { return p.language ? TypingLanguageAtlas() : p.names ? TypingNameAtlas() : TypingUiAtlas(); }

float TextWidth(std::string_view text, float size, bool bold, bool italic) {
    if (!TypingUiAtlas()) return 0;
    float width = 0;
    for (const auto& p : Layout(text, bold, italic)) {
        const auto* atlas = AtlasOf(p);
        if (atlas && p.glyph >= 0) width += Advance(*atlas, p, size / float(atlas->fontSize), italic);
    }
    return width;
}

// Greedy word wrap to `width` px; a word longer than a line is cut.
std::vector<std::string> Wrap(std::string_view text, float size, float width, bool bold, bool italic) {
    std::vector<std::string> lines;
    std::string line;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find(' ', at);
        if (end == std::string_view::npos) end = text.size();
        std::string word(text.substr(at, end - at));
        at = end + 1;
        std::string candidate = line;
        if (!candidate.empty()) candidate += ' ';
        candidate += word;
        if (!line.empty() && TextWidth(candidate, size, bold, italic) > width) { lines.push_back(line); line = word; }
        else line = std::move(candidate);
        while (TextWidth(line, size, bold, italic) > width && line.size() > 1) {   // an over-long word: cut at the width
            size_t cut = line.size();
            while (cut > 1 && TextWidth(line.substr(0, cut), size, bold, italic) > width) --cut;
            while (cut > 1 && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) --cut;
            lines.push_back(line.substr(0, cut));
            line = line.substr(cut);
        }
    }
    if (!line.empty() || lines.empty()) lines.push_back(line);
    return lines;
}

std::vector<std::string> HelpWrap(std::string_view text, float size, float width) {
    // pieces: each ends at a break opportunity; `soft` = the break is a soft hyphen, `space` = a blank follows, otherwise (after "-") none
    struct Piece { std::string text; bool soft, space; };
    std::vector<Piece> pieces;
    std::string cur;
    constexpr std::string_view kSoft = "\xC2\xAD";
    for (size_t i = 0; i < text.size();) {
        if (text.compare(i, 2, kSoft) == 0) { pieces.push_back({cur, true, false}); cur.clear(); i += 2; continue; }
        const char c = text[i++];
        if (c == ' ') { pieces.push_back({cur, false, true}); cur.clear(); continue; }
        cur += c;
        if (c == '-' && i < text.size() && text[i] != ' ') { pieces.push_back({cur, false, false}); cur.clear(); }
    }
    pieces.push_back({cur, false, false});
    std::vector<std::string> lines;
    std::string line;       // the current line, as shown when it ends here (soft hyphen -> "-" is added on a break)
    bool lineSoft = false, lineSpace = false;
    for (const auto& p : pieces) {
        const std::string joined = line + (lineSpace && !line.empty() ? " " : "") + p.text;
        if (!line.empty() && TextWidth(joined + (p.soft ? "-" : ""), size, true) > width) {
            lines.push_back(line + (lineSoft ? "-" : ""));
            line = p.text;
        } else line = joined;
        lineSoft = p.soft; lineSpace = p.space;
    }
    if (!line.empty() || lines.empty()) lines.push_back(line);
    return lines;
}

float ParaCapWidth(float size) { return size * 1.15f + 4.f; }

std::vector<ParaLine> LayoutParagraph(std::string_view text, float size, float width) {
    std::vector<ParaLine> lines(1);
    const float space = size * .3f;
    size_t at = 0;
    auto newLine = [&] { lines.emplace_back(); };
    while (at <= text.size()) {
        size_t end = at;
        while (end < text.size() && text[end] != ' ' && text[end] != '\n') ++end;
        const std::string word(text.substr(at, end - at));
        const bool breakAfter = end < text.size() && text[end] == '\n';
        if (!word.empty()) {
            const bool cap = word.size() >= 3 && word.front() == '[' && word.back() == ']';
            ParaPart part{cap ? word.substr(1, word.size() - 2) : word, cap, 0, cap ? ParaCapWidth(size) : TextWidth(word, size, false)};
            ParaLine* line = &lines.back();
            if (!line->parts.empty() && line->width + space + part.width > width) { newLine(); line = &lines.back(); }
            if (!line->parts.empty()) line->width += space;
            part.x = line->width;
            line->width += part.width;
            line->parts.push_back(std::move(part));
        }
        if (breakAfter) newLine();
        at = end + 1;
    }
    return lines;
}

std::string Truncate(std::string_view text, float size, float width, bool bold) {
    if (TextWidth(text, size, bold) <= width) return std::string(text);
    constexpr std::string_view dots = "...";
    size_t cut = text.size();
    while (cut > 0 && TextWidth(std::string(text.substr(0, cut)) + std::string(dots), size, bold) > width) {
        --cut;
        while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    }
    return std::string(text.substr(0, cut)) + std::string(dots);
}

namespace {
// `text` wrapped to `width`, at most `maxRows` rows (0 = any): the rows beyond are folded into the last one, which is cut with "...".
std::vector<std::string> FitRows(std::string_view text, float size, float width, bool bold, size_t maxRows) {
    // Wrap() is far more than linear in the text length (0.3 s for 1000 bytes, 18 s for 4000) and runs every frame: whatever a
    // caller passes (messages quote file contents) is cut to 600 bytes on a character boundary first.
    constexpr size_t kMaxBytes = 600;
    std::string clipped;
    if (text.size() > kMaxBytes) {
        size_t cut = kMaxBytes;
        while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
        clipped = std::string(text.substr(0, cut)) + "...";
        text = clipped;
    }
    auto rows = Wrap(text, size, width, bold);
    if (maxRows && rows.size() > maxRows) {
        std::string last = rows[maxRows - 1];
        for (size_t i = maxRows; i < rows.size(); ++i) last += " " + rows[i];
        rows.resize(maxRows);
        rows.back() = Truncate(last, size, width, bold);
    }
    return rows;
}
}  // namespace

PlacedRow PlanListRow(std::string_view item, std::string_view tag, float baseline) {
    PlacedRow row;
    float left = kRowLeft + 4, right = kRowRight - 4;
    if (!tag.empty()) {
        row.hasTag = true;
        const float tagWidth = TextWidth(tag, 13, true);
        row.tag = {std::string(tag), right - tagWidth, baseline - 1.5f, 13, true, false, false};
        right -= tagWidth + 6;
    }
    float size = 19;
    const float width = TextWidth(item, size, true), room = right - left;
    std::string text(item);
    if (width > room) {
        size = std::max(tag.empty() ? 1.f : 11.f, size * room / width);
        if (!tag.empty() && TextWidth(text, size, true) > room) text = Truncate(text, size, room, true);
    }
    const float shown = TextWidth(text, size, true);
    row.title = {std::move(text), tag.empty() ? (kRowLeft + kRowRight) * .5f - shown * .5f : left + (room - shown) * .5f, baseline, size, true, false, false};
    return row;
}

std::vector<PlacedLine> PlanConfirm(const EditorView& view) {
    constexpr float kSizes[] = {19, 18, 17, 16, 15, 14, 13};
    std::vector<PlacedLine> out;
    for (int attempt = 0; attempt <= int(std::size(kSizes)); ++attempt) {
        const bool capped = attempt == int(std::size(kSizes));
        const float size = kSizes[capped ? std::size(kSizes) - 1 : size_t(attempt)];
        const float pitch = std::round(size * 22.f / 19.f), gap = std::round(size * 6.f / 19.f);
        out.clear();
        float y = kConfirmTextTop;
        for (size_t i = 0; i < view.lines.size(); ++i) {
            const bool isNew = i == 1;
            for (auto& part : FitRows(view.lines[i], size, 340, isNew, capped ? (i < 2 ? 2 : 1) : 0)) {
                out.push_back({std::move(part), kPanelLeft, y, size, isNew, false, isNew});
                y += pitch;
            }
            y += gap;
        }
        if (!out.empty() && out.back().baseline <= kConfirmLastBaseline) return out;
        if (out.empty()) return out;
    }
    return out;
}

std::vector<PlacedLine> PlanNotice(std::string_view message) {
    constexpr float kSizes[] = {15, 13, 12};
    std::vector<PlacedLine> out;
    if (message.empty()) return out;
    for (size_t k = 0; k < std::size(kSizes); ++k) {
        const float size = kSizes[k];
        auto rows = FitRows(message, size, 336, false, k + 1 == std::size(kSizes) ? 2 : 0);
        if (rows.size() > 2) continue;
        const float pitch = size + 2;
        for (size_t i = 0; i < rows.size(); ++i)
            out.push_back({rows[i], kPanelCentre, kNoticeBaseline - pitch * float(rows.size() - 1 - i), size, false, true, false});
        return out;
    }
    return out;
}

std::vector<PlacedLine> PlanStripMessage(std::string_view message) {
    constexpr float kSizes[] = {18, 16, 14, 13};
    std::vector<PlacedLine> out;
    if (message.empty()) return out;
    for (size_t k = 0; k < std::size(kSizes); ++k) {
        const float size = kSizes[k], pitch = std::round(size * 1.17f);
        const bool last = k + 1 == std::size(kSizes);
        const size_t fits = size_t((kStripLastBaseline - kStripFirstBaseline) / pitch) + 1;
        auto rows = FitRows(message, size, kStripWidth, true, last ? fits : 0);
        if (rows.size() > fits) continue;
        out.clear();
        for (size_t i = 0; i < rows.size(); ++i) out.push_back({rows[i], kStripCentre, kStripFirstBaseline + pitch * float(i), size, true, true, false});
        return out;
    }
    return out;
}
}  // namespace game::ui
