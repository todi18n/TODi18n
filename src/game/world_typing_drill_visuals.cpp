#include <fstream>
#include "game/world_typing_drill_visuals.h"
#include "game/world_internal.h"
#include "game/config_ui_draw.h"
#include "game/tutorial_text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace game {
namespace {

// Original data tables at 0x00589214 (icons), 0x0058924C (labels),
// and 0x005894D8 (description sprite, x, y). The native controller's
// category order differs from this authored menu order.
struct Entry {
    int exercise, icon, label, description;
    float descriptionY;
};
constexpr std::array<Entry,14> kEntries = {{
    {0, 0xEB2, 0x278, 0x269, 372},
    {1, 0xEB3, 0x279, 0x269, 372},
    {2, 0xEB4, 0x27A, 0x269, 372},
    {6, 0xEAF, 0x26D, 0x267, 372},
    {7, 0xEB0, 0x26E, 0x267, 372},
    {8, 0xEB1, 0x26F, 0x267, 372},
    {3, 0xEAA, 0x272, 0x265, 372},
    {4, 0xEAB, 0x273, 0x265, 372},
    {5, 0xEAC, 0x274, 0x265, 372},
    {9, 0xEB6, 0x275, 0x26A, 372},
    {10,0xEB7, 0x276, 0x26A, 372},
    {11,0xEB8, 0x277, 0x26A, 372},
    {12,0xEB5, 0x270, 0x268, 360},
    {13,0xEAE, 0x271, 0x266, 372},
}};

void Sprite(World::Impl& w, int source, float x, float y, float depth,
            uint32_t flags=0, float scale=1, float brightness=1) {
    SpriteDef d;
    d.id=0x4000+source;
    d.x=x; d.y=y; d.depth=depth;
    d.sx=d.sy=scale;
    d.flags=flags;
    d.source=0x004A7CD0;
    if(flags&0x2000) {
        d.tinted=true;
        d.tint[0]=d.tint[1]=d.tint[2]=brightness;
    }
    w.hudSprites.push_back(d);
}

float WrappedOffset(float offset, int count) {
    const float span=210.f*count;
    while(offset < -420.f) offset+=span;
    while(offset > 210.f*(count-2)) offset-=span;
    return offset;
}

EnemyTask MakeAgent(World::Impl& w) {
    // Source 0x004A57EE / 0x00409560. The offline importer verifies that
    // skeleton 0x39 and its attachment deformation data match the native
    // hierarchy. Source trn.bin motions 0x343 / 0x345 are byte-identical to
    // native 0x31A / 0x31C; its model bindings retain the original PC artwork.
    EnemyTask agent;
    agent.fn=0x00409560;
    agent.anim.kind=0x39;
    agent.anim.drawFlags=1;
    agent.anim.rotOrder=1;
    agent.nodeCb=0x00411050;
    agent.framed=true;
    agent.frame=w.cam.inverse;
    agent.frameMv=Mat4::Identity();
    agent.pos[0]=-10; agent.pos[1]=-22; agent.pos[2]=-27;
    agent.rot[2]=0xFD80; agent.rot[1]=0x8E88;
    const Skeleton& skeleton=w.EnemySkeleton(0x39);
    auto resident=[&](int model) {
        if(model>0 && size_t(model)<w.modelLoaded.size() && !w.modelLoaded[size_t(model)])
            w.ProcessRequest({0x50,uint32_t(model)});
    };
    for(const auto& node:skeleton.nodes) {
        if(node.index<0 || node.index>=int(agent.anim.nodes.size())) continue;
        auto& slot=agent.anim.nodes[size_t(node.index)];
        slot.model=int(node.modelId);
        slot.used=true;
        resident(w.typingReference.NativeEnemyModel(0x39,node.index,slot.model));
    }
    // Source init replaces node5's hand with the pointing-hand mesh.
    agent.anim.nodes[5].model=w.typingReference.SourceModel(0x1619);
    resident(agent.anim.nodes[5].model);
    const uint32_t attachment=w.exe.U32(0x0052ED08+0x39*4);
    if(w.exe.InData(attachment)) {
        const uint32_t definitions=w.exe.U32(attachment+4);
        for(uint32_t i=0;i<w.exe.U32(attachment) && i<32;++i) {
            const uint32_t definition=w.exe.U32(definitions+4*i);
            if(definition && w.exe.InData(definition))
                resident(w.typingReference.NativeEnemyModel(0x39,-1,int(w.exe.U32(definition))));
        }
    }
    return agent;
}

void Agent(World::Impl& w, int age, int firstMotion=0x31A, int second=0x31C, float yOffset=0.f) {
    EnemyTask agent=MakeAgent(w);
    agent.pos[1]+=yOffset;
    const Skeleton& skeleton=w.EnemySkeleton(0x39); (void)skeleton;
    const int firstTicks=firstMotion==0x31A?50:std::max(1,MotionTicks(w.exe,firstMotion)-1);
    w.AnimSetMotion(agent,age<firstTicks?firstMotion:second);
    agent.anim.counter[0]=age<firstTicks?age:std::max(0,age-firstTicks-2);
    if(firstMotion==0x31A && age>=50 && age<=52) {
        // The source switches at intro tick49, with a two-tick blend request
        // (three interpolation steps in the existing native animation system).
        const int slots=w.exe.S16(0x004E0724+0x39*2);
        const Motion* intro=w.EnemyMotion(0x31A,slots);
        if(intro && intro->SizeConsistent()) {
            float next[3];
            intro->RootPosition(24,agent.anim.root);
            intro->RootPosition(25,next);
            for(int k=0;k<3;++k) agent.anim.root[k]+=(next[k]-agent.anim.root[k])*.5f;
            for(int slot=0;slot<slots && slot<int(agent.anim.nodes.size());++slot) {
                int16_t from[3],to[3];
                intro->Rotation(24,slot,from); intro->Rotation(25,slot,to);
                for(int k=0;k<3;++k) {
                    const int delta=int16_t(uint16_t(to[k]-from[k]));
                    agent.anim.nodes[size_t(slot)].cur[k]=from[k]+delta/2;
                }
            }
            agent.anim.counter[0]=50;
            w.AnimBlendTo(agent,0x31C,0,2);
            agent.anim.counter[0]=age;
        }
    }
    const size_t first=w.draws.size();
    w.AnimDraw(agent);
    for(size_t i=first;i<w.draws.size();++i) w.draws[i].fn=0x00409560;
}

} // namespace

bool TypingDrillSelectionVisuals(World::Impl& w) {
    if(!w.typingReference.Available() || !w.typingReference.SourceSprite(0x4EC2)) return false;
    auto& ui=w.typingDrill;
    std::vector<const Entry*> available;
    for(const auto& entry:kEntries)
        if(entry.exercise==13 || ui.controller.unlocked(entry.exercise)) available.push_back(&entry);
    auto position=[&](int exercise) {
        for(size_t i=0;i<available.size();++i)
            if(available[i]->exercise==exercise) return int(i);
        return -1;
    };
    int selected=position(ui.selected);
    if(selected<0) selected=0;
    const Entry& entry=*available[selected];
    const uint64_t frame=uint64_t(std::max(0,w.frame));
    if(ui.visualSelected<0) {
        ui.visualSelected=entry.exercise;
        ui.visualPrevious=entry.exercise;
        ui.visualChangedFrame=frame;
    } else if(ui.visualSelected!=entry.exercise) {
        ui.visualPrevious=ui.visualSelected;
        ui.visualSelected=entry.exercise;
        ui.visualChangedFrame=frame;
        ui.visualDescription=true;
    }

    // Background helper 0x0049FEF0: five columns of 128-pixel tiles.
    for(int i=0;i<20;++i) Sprite(w,0xE83+i,float(i%5)*128,float(i/5)*128,200);
    Sprite(w,0xEC2,320,54,1,0xA);

    const int count=int(available.size());
    const int previous=position(ui.visualPrevious);
    const float phase=std::min(1.f,float(frame-ui.visualChangedFrame+1)/10.f);
    int direction=selected-previous;
    if(direction>count/2) direction-=count;
    if(direction<-(count/2)) direction+=count;
    const bool sliding=previous>=0 && previous!=selected && phase<1;
    for(int i=0;i<count;++i) {
        float offset=WrappedOffset(210.f*(i-selected),count);
        float brightness=i==selected?1.f:.3f;
        if(sliding) {
            offset=WrappedOffset(WrappedOffset(210.f*(i-previous),count)-210.f*direction*phase,count);
            if(i==previous) brightness=1.f-.7f*phase;
            else if(i==selected) brightness=.3f+.7f*phase;
        }
        // Item helper 0x004A80A0 clips the right-hand cards before submission.
        if(offset+216>740) continue;
        Sprite(w,0xEA9,216+offset,90,100);
        Sprite(w,available[i]->icon,192+offset,131,90,0x2000,1,brightness);
    }

    const float pulse=1.f+.05f*std::sin(float(frame%60)*6.2831853071795864769f/60.f);
    Sprite(w,0xEA8,322,194,32.1f,0x200A,pulse);
    // 0x004A7EB4 sets the original target's light to (1, 1, .2).
    w.hudSprites.back().tint[2]=.2f;
    Sprite(w,entry.label,260,84,65);

    // Original arrows: fully visible for eight ticks, then fade until tick45.
    const int tick=int(frame%60);
    if(tick<45) {
        const float alpha=tick<8?1.f:float(45-tick)/45.f;
        Sprite(w,0xEBA,100,136,2);
        w.hudSprites.back().alpha=alpha;
        Sprite(w,0xEBA,542,136,2,0x17);
        w.hudSprites.back().alpha=alpha;
    }

    // Source 0x004A8140 shows the general introduction for three seconds,
    // then the selected drill's description. Both balloons use original art.
    if(!ui.visualDescription&&ui.visualAge<=180) {
        Sprite(w,0x264,206,392,.98f,9);
        Sprite(w,0xEBF,144,432,1,9);
    } else {
        Sprite(w,entry.description,210,entry.descriptionY,30.98f,9);
        Sprite(w,0xEBE,144,365,31,9);
    }
    Agent(w,ui.visualDescription?int(frame-ui.visualChangedFrame):ui.visualAge);
    return true;
}


// ---------------------------------------------------------------------------------------------------------------------
// Tutorial mode lesson select. Todus 0x49DEF0 (init), 0x49E000 (frame), 0x49E360 (speech box), 0x49E640 (filmstrip slide).
// The art is the Drill select's (same background tiles, frame 0xEA9, target 0xEA8, arrows 0xEBA, balloon 0xEBE / 0xEBF) with the
// lesson sprites: title 0xD9B, icons table 0x58BE24, "Lesson_N" 0xD0C+n (0xEC5 for the fifth), descriptions table 0x58C4F0.
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int kLessonIcon[5] = {0xD07, 0xD08, 0xD0A, 0xD09, 0x7C0};
struct LessonDesc { int sprite; float y; };
constexpr LessonDesc kLessonDesc[5] = {{0xCEF, 394}, {0xCF0, 394}, {0xCF3, 377}, {0xCF1, 394}, {0xCF2, 377}};
}

namespace {
std::string LessonProgressPath(World::Impl& w) { return w.cfg.savePath.empty() ? std::string() : w.cfg.savePath + ".typing.lessons"; }
}
void TodLessonProgressLoad(World::Impl& w) {
    auto& l = w.front.lesson;
    if (l.loaded) return;
    l.loaded = true;
    const std::string path = LessonProgressPath(w);
    if (path.empty()) return;
    std::ifstream f(path, std::ios::binary);
    char g[4];
    if (f.read(g, 4))
        for (int i = 0; i < 4; ++i) l.progress[i] = uint8_t(g[i]);
}
void TodLessonProgressSave(World::Impl& w) {
    const std::string path = LessonProgressPath(w);
    if (path.empty()) return;
    char g[4];
    for (int i = 0; i < 4; ++i) g[i] = char(w.front.lesson.progress[i]);
    std::ofstream(path, std::ios::binary | std::ios::trunc).write(g, 4);
}

void TodLessonSelectInit(World::Impl& w) {
    TodLessonProgressLoad(w);
    auto& l = w.front.lesson;
    l.count = 2;
    if (l.progress[0] > 3 && l.progress[1] > 3) l.count = 3;
    if (l.progress[2] > 0) l.count = 4;
    if (l.progress[3] > 0) l.count = 5;
    l.prev = l.cursor = std::clamp(l.cursor, 0, 4);
    l.age = 0; l.introTicks = 0; l.scroll = 0; l.fade = 0; l.moved = false; l.moveFrame = 0;
    l.locked = l.cursor >= l.count;
    w.TypingSound(0x10000028);  // 0x49DEF0: the lesson select's music
}

int TodLessonSelectFrame(World::Impl& w, bool left, bool right, bool confirm, bool cancel) {
    auto& l = w.front.lesson;
    int result = 0;
    ++l.age;
    // Background helper 0x49E000: tiles 0xE83.. then the title 0xD9B.
    for (int i = 0; i < 20; ++i) w.TodSprite(0xE83 + i, float(i % 5) * 128, float(i / 5) * 128, 200, 0);
    // A translated text (lang/LANG.menu) replaces its sprite; drawn as Configuration Mode's film strip does (same layout, ui_draw helpers).
    const auto* titleText = TutorialTextFor(0xD9B);
    if (titleText) ui::Title(w, 321, 72, titleText->text, 41); else w.TodSprite(0xD9B, 320, 54, 1, 0xA);

    // 0x49E640: a change of the cursor starts a slide of 210 px (21 px a frame) with a fade (0.2 + 0.08 a frame).
    if (l.prev != l.cursor) {
        const int d = std::abs(l.cursor - l.prev);
        l.scroll = d == 1 ? (l.prev <= l.cursor ? 210.f : -210.f) : (l.prev <= l.cursor ? -210.f : 210.f);
        l.prev = l.cursor;
        l.fade = .2f;
    }
    if (l.scroll != 0) {
        l.scroll += l.scroll >= 0 ? -21.f : 21.f;
        l.fade += .08f;
    }
    int idx = l.cursor < 2 ? l.cursor + 3 : l.cursor - 2;
    for (int slot = -1; slot < 3; ++slot, idx = (idx + 1) % 5) {
        const float base = float(slot * 210 - 210) + l.scroll + 216.f;
        w.TodSprite(0xEA9, base, 90, 150, 0);
        if (!(idx <= l.count - 1)) continue;
        float b;
        if (l.scroll == 0) b = slot == 1 ? 1.f : .2f;
        else if (slot == 1) b = l.fade;
        else b = slot == (l.scroll >= 0 ? 0 : 2) ? 1.2f - l.fade : .2f;
        w.TodSprite(kLessonIcon[idx], base - 24, 131, 100, 0x2000);
        if (!w.hudSprites.empty()) {
            auto& d = w.hudSprites.back();
            d.tinted = true; d.tint[0] = d.tint[1] = d.tint[2] = std::clamp(b, 0.f, 1.f);
        }
    }
    const int labelSprite = l.cursor == 4 ? 0xEC5 : 0xD0C + l.cursor;
    if (const auto* label = TutorialTextFor(labelSprite)) ui::StripSelectorName(w, label->text); else w.TodSprite(labelSprite, 260, 84, 65, 0);

    // 0x49E360: the pulsing target, the arrows, the speech box.
    const int tick = w.frame % 60;
    const float pulse = 1.f + .05f * std::sin(float(tick) * 6.2831853071795864769f / 60.f);
    w.TodSprite(0xEA8, 322, 194, 32.1f, 0x200A);
    if (!w.hudSprites.empty()) {
        auto& d = w.hudSprites.back();
        d.sx = d.sy = pulse; d.tinted = true; d.tint[0] = d.tint[1] = 1.f; d.tint[2] = .2f;
    }
    if (tick < 45) {
        const float alpha = tick < 8 ? 1.f : float(45 - tick) / 45.f;
        w.TodSprite(0xEBA, 100, 136, 2, 0, alpha);
        w.TodSprite(0xEBA, 542, 136, 2, 0x17, alpha);
    }
    if (l.introTicks <= 0xB4) {
        if (const auto* text = TutorialTextFor(0xCEE)) ui::StripCaption(w, text->text); else w.TodSprite(0xCEE, 210, 392, .98f, 9);
        w.TodSprite(0xEBF, 144, 432, 1, 9);
        ++l.introTicks;
    } else {
        const LessonDesc& dsc = l.cursor >= l.count ? LessonDesc{0xCF4, 394} : kLessonDesc[l.cursor];
        if (const auto* text = TutorialTextFor(dsc.sprite)) ui::StripCaption(w, text->text); else w.TodSprite(dsc.sprite, 210, dsc.y, 30.98f, 9);
        w.TodSprite(0xEBE, 144, 365, 31, 9);
    }

    // Input (only when the slide has finished, like the original).
    if (l.scroll == 0) {
        bool moved = false;
        if (left) { l.cursor = l.cursor - 1 < 0 ? 4 : l.cursor - 1; moved = true; }
        else if (right) { l.cursor = l.cursor + 1 > 4 ? 0 : l.cursor + 1; moved = true; }
        if (moved) {
            w.Sound(0xA9);
            l.locked = l.cursor >= l.count;
            l.moved = true;
            l.moveFrame = l.age;
        } else if (confirm && l.cursor < l.count) {
            w.Sound(0x121A9);
            result = 2;
        } else if (cancel) {
            w.Sound(0x100A0);
            w.Sound(0x500A9);
            result = 1;
        }
    }
    // The agent: 0x343 (native 0x31A) then 0x345 (0x31C); after a move 0x343 again, or the shrug 0x349 / 0x34A (native 0x320 / 0x321) for a locked lesson.
    const int agentAge = l.moved ? l.age - l.moveFrame : l.age;
    // The TOD instructor (keyboard tray and straps): Draw() swaps in the source models only while the typing reference is active,
    // which the TOD front end turns off (world_front.cpp); the Drill select does the same around its whole frame.
    const bool previousReference = w.typingReferenceActive, previousTyping = w.cfg.portTyping;
    if (w.typingReference.Available()) {
        w.typingReferenceActive = w.cfg.portTyping = true;
        if (w.modelLoaded.size() < 0x8000) w.modelLoaded.resize(0x8000);
    }
    if (l.moved && l.locked) Agent(w, agentAge, 0x320, 0x321);
    else Agent(w, agentAge);
    w.typingReferenceActive = previousReference; w.cfg.portTyping = previousTyping;
    return result;
}


// The select screens' agent with the reference models swapped in (for the Configuration Mode strip).
void TodSelectAgent(World::Impl& w, int age, int firstMotion, int second, float yOffset) {
    const bool previousReference = w.typingReferenceActive, previousTyping = w.cfg.portTyping;
    if (w.typingReference.Available()) {
        w.typingReferenceActive = w.cfg.portTyping = true;
        if (w.modelLoaded.size() < 0x8000) w.modelLoaded.resize(0x8000);
    }
    Agent(w, age, firstMotion, second, yOffset);
    w.typingReferenceActive = previousReference; w.cfg.portTyping = previousTyping;
}

// The lesson screen's instructor (Todus 0x49C2D0): the Drill agent with the lesson's pose, motion and counter.
void TodLessonAgent(World::Impl& w, int motion, int counter, const float pos[3], const int rot[3]) {
    EnemyTask agent=MakeAgent(w);
    agent.framed=false;  // world space: the held camera of the lesson screen looks through the open lid
    for(int k=0;k<3;++k) { agent.pos[k]=pos[k]; agent.rot[k]=rot[k]; }
    w.AnimSetMotion(agent,motion);
    agent.anim.counter[0]=counter;
    const size_t first=w.draws.size();
    w.AnimDraw(agent);
    for(size_t i=first;i<w.draws.size();++i) w.draws[i].fn=0x00409560;
    // The laptop lid hides everything below his waist in the original: drop the parts below the pelvis (legs, forearms and hands at rest);
    // a raised (pointing) hand stays.
    if(w.draws.size()>first) {
        const float waist=w.draws[first].world.m[13]-0.2f;  // the pelvis (node 1); the tray (node 9) hangs just below it
        w.draws.erase(std::remove_if(w.draws.begin()+first+1,w.draws.end(),[&](const WorldDraw& d){ return d.node!=9 && d.world.m[13]<waist; }),w.draws.end());
    }
}

} // namespace game
