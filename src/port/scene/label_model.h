#pragma once
#include <cmath>
#include <memory>
#include "game/model.h"
#include "game/ui_label.h"
#include "render/asset_store.h"
#include "scene/label_glyphs.h"

namespace port {
// The generated label models (game::kLabelModelBase + n): the curved strip of the menu drum's entries (original model 21410+, one textured
// band bent around the drum) at the width of the label's text, textured with the picture game::RenderLabel makes of it.
inline bool LabelModel(AssetStore& assets, int id, game::Model& model, std::string& pol) {
    const int number = id - game::kLabelModelBase;
    if (number < 0 || number > 16) return false;
    const std::string_view text = game::LabelText(number);
    if (text.empty()) return false;
    game::Model original;
    std::string originalPol;
    // the label of the original's letters (14-vertex band of "Original mode") if the supplied textures allow it, else rendered text on the 10-vertex band
    game::LabelImage picture;
    bool fromOriginal = label_glyphs::Build(assets, text, picture);
    const int bandKey = fromOriginal ? 1 : 9;
    if (!assets.ModelById(uint32_t(assets.SourceModel(0x13A2 + bandKey)), original, &originalPol) || original.meshes.size() != 1 ||
        original.meshes[0].strips.size() != 1) return false;
    if (!fromOriginal) picture = game::RenderLabel(text);
    if (picture.width == 0) return false;
    auto image = std::make_unique<RgbaImage>();
    image->width = picture.width; image->height = picture.height;
    image->pixels = std::move(picture.rgba);
    const std::string name = "drum" + std::to_string(number);
    assets.SetGeneratedTexture(name, std::move(image));
    model = original;
    pol = originalPol;
    auto& mesh = model.meshes[0];
    mesh.textureBank = "label:" + name;
    mesh.material.words[8] = 0;
    float vMin = 1e9f, vMax = -1e9f;
    for (const auto& v : mesh.strips[0].vertices) { vMin = std::min(vMin, v.uv[1]); vMax = std::max(vMax, v.uv[1]); }
    if (fromOriginal) {
        // a picture like the original 256 x 64 ones: the band shows its top 48 rows and keeps the band's own width; row 0 of the picture is the band's top
        for (auto& v : mesh.strips[0].vertices) {
            v.uv[0] = v.uv[0] < 0.5f ? 0.f : 1.f;
            v.uv[1] = (1.f - (v.uv[1] - vMin) / (vMax - vMin)) * (float(label_glyphs::kBandRows) / float(label_glyphs::kHeight));
        }
        return true;
    }
    // rendered text: the band (2.22 units) shows all 64 rows and takes the width of the picture
    const float half = 2.22f / 64.f * float(picture.width) * 0.5f;
    for (auto& v : mesh.strips[0].vertices) {
        v.pos[0] = v.pos[0] < 0 ? -half : half;
        v.uv[0] = v.uv[0] < 0.5f ? 0.f : 1.f;
        v.uv[1] = 1.f - (v.uv[1] - vMin) / (vMax - vMin);
    }
    model.sphere[3] = std::max(model.sphere[3], half);
    return true;
}
}
