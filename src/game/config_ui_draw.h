#pragma once
#include <initializer_list>
#include <string_view>
#include <vector>
#include "game/config_editor.h"
#include "game/config_ui.h"
#include "game/config_ui_text.h"
#include "game/world_internal.h"

namespace game::ui {
// Left aligned at x, centred on cx, with the baseline at y.
void Text(World::Impl& w, float x, float baseline, std::string_view text, float size, uint32_t argb = kGreen, bool bold = true, bool italic = false);
void TextCentered(World::Impl& w, float cx, float baseline, std::string_view text, float size, uint32_t argb = kGreen, bool bold = true, bool italic = false);
void Fill(World::Impl& w, float x0, float y0, float x1, float y1, uint32_t argb);
void Outline(World::Impl& w, float x0, float y0, float x1, float y1, uint32_t argb);  // 1 px
// The panel title: dark green bar with faded ends, black text (original: x 250..502, y 58..79).
void TitleBar(World::Impl& w, std::string_view text);
// The list area of the panel: rows 22 px high every 32 px from y 94, x 272..481; the selected row filled. Draws the scroll
// indicators (arrows and a thin bar at the right edge) when entries are hidden.
void List(World::Impl& w, const ScrollList& list, const std::vector<std::string>& items,
          const std::vector<std::string>& tags = {}, const std::vector<bool>& untranslated = {});
// The menu drum's label of an entry that has no 3D model (Configuration Mode): serif text on the drum, `angle` radians from the front
// (0 = selected), `scale` the entry's size factor (1.6 selected) and `light` its brightness (0.5 .. 1). Squashed by the drum's curvature.
void Title(World::Impl& w, float cx, float baseline, std::string_view text, float size);
// The film-strip screens' (Configuration Mode, the tutorial's lesson select) item name in the gap of the selector's top line (x 252..392): yellow
// capitals with a shadow, shrunk to fit; and the speech bubble's text (x 191..624, y 303..414): white italic, wrapped, centred in both directions.
void StripSelectorName(World::Impl& w, std::string_view name);
void StripCaption(World::Impl& w, std::string_view text);
// A tutorial slide paragraph (config_ui_text.h LayoutParagraph): the block of left-aligned lines is centred on (cx, cy), shrunk until it fits
// `width` x `height`; `[F]` words are keycaps.
void Paragraph(World::Impl& w, float cx, float cy, std::string_view text, float size, float width, float height, uint32_t argb, bool centered = false);
void DrumLabel(World::Impl& w, std::string_view text, float angle, float scale, float light);
// One row of the key help in the left panel with its top at y: the action right-aligned at x 100, then the keycaps ("Up", "Down", "Enter", "Esc" ...).
// The tutorial's lesson screens draw their SELECT / OK / SKIP help with the same caps.
void KeyHelp(World::Impl& w, float y, std::string_view action, std::initializer_list<const char*> keys);
// The whole editor screen on the laptop: left panel (language, key help) and right panel (title, list or entry views).
void Editor(World::Impl& w, const EditorView& view, std::string_view languageName);
}  // namespace game::ui
