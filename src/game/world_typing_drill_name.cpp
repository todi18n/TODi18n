#include "game/world_typing_drill_name.h"
#include "game/world_typing_drill_result_visuals.h"
#include "game/world_internal.h"
#include "game/menu_text.h"
#include "game/typing_names.h"

#include <algorithm>
#include <cmath>

namespace game {
namespace {
void Sprite(World::Impl& world,int id,float x,float y,float depth,float sx=1,float sy=1,
            float alpha=1,uint32_t flags=5) {
    const size_t before=world.hudSprites.size();
    world.TypingSprite(id,x,y,alpha,depth,flags,0x00498250);
    if (world.hudSprites.size()!=before) {
        world.hudSprites.back().sx=sx;
        world.hudSprites.back().sy=sy;
    }
}
void Glyph(World::Impl& world,char32_t c,int index,float alpha) {
    const float x=320+world.focal*(float(index)*.11599999666213989f-.2200000137090683f)/3;
    const float y=240-world.focal*.04399999976158142f/3;
    if (c>=128) {
        const float pixels=world.focal*.15f/3;
        NameAtlasGlyph(world,c,x-pixels*.5f,y-pixels*.5f,pixels,
                       (uint32_t(std::clamp(alpha,0.f,1.f)*255.f+.5f)<<24)|0x00343459u);
        return;
    }
    if (c<32 || c>127) return;
    const int slot=c-32;
    const float a=8000.f/(8000.f-.5f),z=a-.5f*a/3;
    const size_t before=world.hudSprites.size();
    world.TypingSprite(0xF74+slot,x,y,alpha,.9f/(1-z),0x200A,0x00498578);
    if (world.hudSprites.size()==before) return;
    auto& draw=world.hudSprites.back();
    const float pixels=world.focal*.15f/3;
    draw.sx=pixels/512; draw.sy=pixels/256;
    draw.atlas=true; draw.tinted=true;
    draw.tint[0]=.667f; draw.tint[1]=.804f; draw.tint[2]=.992f;   // fill sampled from the original's dialog (170,205,253); the outline stays black
    draw.uv[0]=float((slot%16)*32)/512;
    draw.uv[1]=float((slot/16+1)*32)/256;
    draw.uv[2]=draw.uv[0]+32.f/512;
    draw.uv[3]=draw.uv[1]-32.f/256;
}
void Draw(World::Impl& world,const TypingDrillNameUi& ui) {
    // Tod_e 0x498250 with flags 0x834008 = 0x20, the only state the Drill ever draws it in: the "Is this name OK?" slip over the result
    // book (0x40889D / 0x4A789B set 0x20, 0x4088CB / 0x4A78C9 draw with param_2 = (state == 2)).  Editing the name happens inline on the
    // book page ("NAME ENTRY", drawn by the result page itself), never in this popup, so the Arcade report's edit variant (flags 0xB / 0xD:
    // 0xBC8, 0xBBD / 0xBCB, 0xBBC / 0xBBE, ordinal 0xBB2 + rank) has no Drill counterpart (checked against the original on screen, 2026-12-04).
    Sprite(world,0xE36,0,0,30.185001f,80,60,.5f);
    Sprite(world,0xBC6,320,240,10.185001f,1,1,1,0xA);
    Sprite(world,0xBC7,192,237,10.183f);
    Sprite(world,0xBCA,192,187,10.183f);
    Sprite(world,0xBCD,289,242,10.183f);
    Sprite(world,0xBC9,288,268,10.183f);
    Sprite(world,0xBCC,258,ui.confirmation==1?243.f:270.f,10.184f);
    const auto cells=NameCodepoints(ui.name);
    for (size_t i=0;i<cells.size();++i) Glyph(world,cells[i],int(i),1);
    if (ui.saveFailed) {
        constexpr std::string_view message="CANNOT SAVE NAME - ENTER RETRIES";
        MenuTextScaled(world.exe,180,309.6f,std::string(message),0,.45f,world.hudSprites);
    }
}
} // namespace

void NameAtlasGlyph(World::Impl& world,char32_t codepoint,float x,float y,float cell,uint32_t argb,float cellWidth) {
    const auto* atlas=TypingNameAtlas();
    const int glyph=TypingNameGlyph(codepoint);
    if (!atlas || glyph<0 || atlas->fontSize<=0) return;
    const auto& rect=atlas->rects[size_t(glyph)];
    if (cellWidth<=0) cellWidth=cell;
    float scale=cell/float(atlas->fontSize);
    if (float(rect.w)*scale>cellWidth) scale=cellWidth/float(rect.w);   // a wide glyph is narrowed to its cell
    const float width=float(rect.w)*scale,height=float(atlas->boxHeight)*scale;
    world.hud.glyphs.push_back({glyph,x+(cellWidth-width)*.5f,y+cell*.8f-float(atlas->baseline)*scale,width,height,argb,true});
}

void BeginTypingDrillName(World::Impl& world) {
    auto& ui=world.typingDrill.nameUi;
    ui={};
    const auto& controller=world.typingDrill.controller;
    ui.active=controller.result().original && !controller.supplementary() && controller.recordRank()>=0;
}
bool TypingDrillNameActive(const World::Impl& world) {
    return world.gameMode==4 && world.front.menuPage==12 && world.typingDrill.view==4 &&
        world.typingDrill.nameUi.active;
}
bool QueueTypingDrillName(World::Impl& world,std::string_view text) {
    if (!TypingDrillNameActive(world)) return false;
    auto& pending=world.typingDrill.nameUi.text;
    if (pending.size()<64) pending.append(text.substr(0,64-pending.size()));
    return true;
}
bool TypingDrillNameFrame(World::Impl& world,uint32_t buttons) {
    auto& ui=world.typingDrill.nameUi;
    if (!ui.active) {TypingDrillResultsVisuals(world);return true;}
    const bool enter=(buttons&0xCu)!=0 || ui.text.find('\r')!=std::string::npos;
    const bool escape=(buttons&2u)!=0 || ui.text.find('\x1b')!=std::string::npos;
    if (ui.confirmation) {
        if (buttons&0x50u) { ui.confirmation=1;ui.saveFailed=false;world.TypingSound(0x003E16A9u); }
        if (buttons&0xA0u) { ui.confirmation=2;ui.saveFailed=false;world.TypingSound(0x003E16A9u); }
        if (escape || (enter && ui.confirmation==2)) {
            ui.confirmation=0;ui.saveFailed=false;
            world.TypingSound(0x000500A9u);
        } else if (enter) {
            if (world.typingDrill.controller.setOriginalRecordName(ui.name)) {
                ui.active=false;ui.text.clear();
                world.typingDrill.bookUi.nameDone=true;
                world.TypingSound(0x003016A9u);
                TypingDrillResultsVisuals(world);
                return true;
            }
            ui.saveFailed=true;
        }
    } else {
        NameEdit(ui.name,ui.text,5,[&] { world.TypingSound(0x000736A9u); },[&] { world.TypingSound(0x000936A9u); });
        // The original opens confirmation on No, preserving the edit buffer.
        if (enter || escape) { ui.confirmation=2;world.TypingSound(0x000536A9u); }
    }
    ui.text.clear();
    TypingDrillResultsVisuals(world);
    if(ui.confirmation)Draw(world,ui);
    return false;
}
} // namespace game
