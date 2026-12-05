#pragma once
#include "game/world.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace game {
struct TypingDrillNameUi {
    bool active=false,saveFailed=false;
    int confirmation=0; // Editing=0; Yes=1; No=2.
    std::string name,text;
};
void BeginTypingDrillName(World::Impl& world);
bool TypingDrillNameFrame(World::Impl& world,uint32_t buttons); // True after the accepted name is saved.
bool QueueTypingDrillName(World::Impl& world,std::string_view text);
bool TypingDrillNameActive(const World::Impl& world);
// A name character beyond ASCII drawn from the name atlas (typing_names.h) into the cell whose top-left is (x,y) in 640x480
// screen px; `cell` is the cell's height (the same as the glyph height of the ASCII font next to it), `cellWidth` 0 = square.
void NameAtlasGlyph(World::Impl& world,char32_t codepoint,float x,float y,float cell,uint32_t argb,float cellWidth=0);

} // namespace game
