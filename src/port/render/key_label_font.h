#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "game/typing_language.h"
#include "game/world.h"
#include "render/asset_store.h"
#include "render/model_renderer.h"

namespace port {
// The few glyphs the TOD tutorial needs for a non-US keyboard (Z Y Ü Ö Ä ß # + - ^ ´ § ...) as a stroke font, rasterized once into an
// alpha atlas: the bitmap sprite set of the original has only the US labels, and the system font path (UiFont) is Windows only.
class KeyLabelFont {
public:
    // WorldHud::keyLabels -> sprites: for each label an optional plain rectangle, then the glyph.
    void Append(const std::vector<game::WorldHud::KeyLabel>& labels, std::vector<ModelRenderer::SpriteDraw>& out, float horizontalScale = 1, uint32_t listPriority = 0xF);
    static bool Has(uint32_t codePoint);
    // Scripts the stroke font cannot draw (Indic, Arabic script): bitmap glyphs baked by tools/make_keycaps.py into <directory>/<name>.keycaps (name: game::KeyCapsNameFor(layout)); a label
    // the stroke font lacks is looked up there. Cheap to call every frame (reloads only when the language changes).
    void UseLanguageGlyphs(std::string_view languageCode, const std::string& directory = "lang");
private:
    void Build();
    RgbaImage atlas_;
    bool built_ = false;
    struct Caps {
        RgbaImage atlas;                 // 64 x 64 cells in a grid of 16 columns
        std::map<uint32_t, int> slot;    // code point -> cell
    };
    std::string capsCode_;               // language whose .keycaps file is in use ("" = none)
    std::map<std::string, Caps> caps_;   // per language, never freed: the renderer caches textures by address
    Caps* capsNow_ = nullptr;
};
}  // namespace port
