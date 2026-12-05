#pragma once
// Text as a picture, for the 3D label of the menu drum's Configuration Mode entry (the original entries are curved strips textured with their
// text; this one gets a texture rendered from the serif face of lang/ui.atlas).
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace game {

// Model ids >= this are generated labels (outside the original tables and above the world's model slots): id - base = label number.
constexpr int kLabelModelBase = 0x9000;
// The text of label number n ("" if none).
std::string_view LabelText(int number);

struct LabelImage {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;   // width * height * 4, rows top-down
};
// White serif bold text with a dark outline on a transparent background, `height` px tall (the capitals fill about 60 % of it).
// Empty image if lang/ui.atlas is missing.
LabelImage RenderLabel(std::string_view utf8, int height = 64);

}  // namespace game
