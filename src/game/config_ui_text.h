#pragma once
// Text measuring and line placing of the Configuration Mode screens, kept apart from the drawing (config_ui_draw.cpp) so that tests can
// check that every text fits its panel with the real ui atlas metrics (tests/config_ui_fit_test.cpp).
#include <string>
#include <string_view>
#include <vector>
#include "game/config_editor.h"
#include "game/typing_language.h"
#include "game/config_ui_layout.h"

namespace game::ui {
float Advance(const TypingGlyphAtlas& atlas, const Piece& p, float scale, bool italic);
const TypingGlyphAtlas* AtlasOf(const Piece& p);

// Text is UTF-8; `size` is the font size in screen px (the cap height is about .65 of it). Characters the face lacks draw as '?'.
float TextWidth(std::string_view text, float size, bool bold = true, bool italic = false);
// Greedy word wrap to `width` px; a word longer than a line is cut.
std::vector<std::string> Wrap(std::string_view text, float size, float width, bool bold, bool italic = false);
// A paragraph of a tutorial slide: lines left-aligned in a block, `\n` breaks a line, a word written `[F]` is a keycap (a green box with the letter).
struct ParaPart { std::string text; bool cap = false; float x = 0, width = 0; };
struct ParaLine { std::vector<ParaPart> parts; float width = 0; };
float ParaCapWidth(float size);
std::vector<ParaLine> LayoutParagraph(std::string_view text, float size, float width);
// The label of a key-help row (left panel of the tutorial screens): wrapped at spaces, after hyphens and at soft hyphens (U+00AD, drawn as "-" only
// where the line breaks) to at most `maxLines` lines of `width` px.
std::vector<std::string> HelpWrap(std::string_view text, float size, float width);
// `text` cut (at a character) and closed with "..." so that it is at most `width` px wide; unchanged when it fits.
std::string Truncate(std::string_view text, float size, float width, bool bold);

// One line of text at its final place and size; the draw code only paints these.
struct PlacedLine {
    std::string text;
    float x = 0, baseline = 0, size = 19;
    bool bold = true, centered = false, highlight = false;   // highlight: the white "New" line of the confirm screen
};

// Right panel of the editor (screen px, 640x480): text area x 206..550, the confirm buttons start at y 208, the notice line sits at 258.
constexpr float kPanelLeft = 206, kPanelRight = 550, kPanelCentre = 378;
constexpr float kConfirmTextTop = 112, kConfirmLastBaseline = 200, kConfirmButtonsTop = 208;
constexpr float kNoticeBaseline = 258, kNoticeTop = 232;
// The film-strip screen's status line (under the speech bubble, centred at x 407, the screen ends at y 480).
constexpr float kStripCentre = 407, kStripWidth = 420, kStripFirstBaseline = 438, kStripLastBaseline = 472;

// A row of the editor's lists (x 272..481, 22 px high): the item text centred, with an optional short tag ("12/40 30 %", "EN") at the right end.
// Without a tag the text only shrinks to fit (as before); with one the text shrinks first (down to 11 px) and is then cut with "...".
constexpr float kRowLeft = 272, kRowRight = 481;
struct PlacedRow { PlacedLine title, tag; bool hasTag = false; };
PlacedRow PlanListRow(std::string_view item, std::string_view tag, float baseline);

// The text lines of the confirm screen (Old / New / split / note, or the delete / reset question) above the two buttons: 19 px with 6 px
// between the lines; when they would run into the buttons the size shrinks (down to 13) and, last, long lines are cut with "...".
std::vector<PlacedLine> PlanConfirm(const EditorView& view);
// The one-line-or-two notice at the bottom of the editor panel (errors such as "Not saved: this list already has ...", "Saved").
std::vector<PlacedLine> PlanNotice(std::string_view message);
// The status line of the film-strip screen (import / export results, rejection texts of an import).
std::vector<PlacedLine> PlanStripMessage(std::string_view message);
}  // namespace game::ui
