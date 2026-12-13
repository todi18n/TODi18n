#include "game/world_typing_drill.h"
#include "game/world_internal.h"
#include "game/menu_text.h"
#include "game/world_typing_pause.h"
#include "game/world_typing_drill_visuals.h"
#include "game/world_typing_drill_scene.h"
#include "game/world_typing_drill_result_visuals.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace game {
void TypingSettingsLoadOnce(World::Impl& w);   // world_tod_menu.cpp
namespace {
constexpr uint32_t kText = 0xFFEDE9DF;
void Text(World::Impl& w,float x,float y,const std::string& text,float scale=.65f,uint32_t color=kText) {
    const size_t first=w.hudSprites.size();
    MenuTextScaled(w.exe,x,y-12*scale,text,0,scale,w.hudSprites);
    for(size_t i=first;i<w.hudSprites.size();++i) {
        auto& d=w.hudSprites[i];
        d.flags|=0x700; d.depth=.01f; d.tinted=true;
        d.tint[0]=((color>>16)&255)/255.f;d.tint[1]=((color>>8)&255)/255.f;d.tint[2]=(color&255)/255.f;
        d.alpha=((color>>24)&255)/255.f;
    }
}
void StartNow(World::Impl& w,int exercise,bool supplementary) {
    auto& ui=w.typingDrill;
    const auto previousController=ui.controller;
    if(!ui.controller.beginOriginalAttempt(exercise,supplementary))return;
    ui.error.clear();
    auto game=std::make_unique<World>();
    World::Impl* previous=CurrentWorld();
    const bool started=game->Load(w.gameDir,0,&ui.error)&&
        game->StartTypingDrill(exercise,ui.controller,w.seedCounter,&ui.error,&w.cfg.typingOptions);
    SetCurrentWorld(previous);
    if(!started){ui.controller=previousController;ui.view=0;return;}
    ui.game=std::move(game);ui.view=1;ui.resultRow=0;ui.characters.clear();
    ui.cancel=ui.pauseRequest=false;ui.heldDraws.clear();ui.heldSprites.clear();ui.heldGlyphs.clear();
    w.SoundStopAll();if(!supplementary)w.TypingSound(0x000121A9u);
}
// Loading a drill builds a whole second World (game data, models, textures, the event VM) in one frame, which takes seconds
// on a Pi. So the start is deferred by two frames while a LOADING message is drawn, so that it is on screen before the stall.
void Begin(World::Impl& w,int exercise,bool supplementary=false) {
    auto& ui=w.typingDrill;
    if(ui.pendingExercise>=0)return;
    ui.pendingExercise=exercise;ui.pendingSupplementary=supplementary;ui.pendingDelay=2;
}
bool OriginalSelection(World::Impl& w,uint32_t buttons) {
    auto& ui=w.typingDrill;
    constexpr int order[]={0,1,2,6,7,8,3,4,5,9,10,11,12,13};
    std::vector<int> available;
    for(int exercise:order)if(exercise==13||ui.controller.unlocked(exercise))available.push_back(exercise);
    auto at=std::find(available.begin(),available.end(),ui.selected);
    if(at==available.end()){ui.selected=available.front();at=available.begin();}
    int position=int(at-available.begin());
    int direction=(buttons&(0x40|0x10))?-1:(buttons&(0x80|0x20))?1:0;
    const uint32_t held=(w.held&0xfff)|((w.held>>16)&0xfff);
    const int heldDirection=(held&0x50u)?-1:(held&0xA0u)?1:0;
    if(heldDirection!=ui.cursorHeldDirection){ui.cursorHeldDirection=heldDirection;ui.cursorHeldTicks=0;}
    else if(heldDirection&&++ui.cursorHeldTicks>=60)direction=heldDirection;
    bool confirm=(buttons&0xc)!=0;
    const bool sliding=ui.visualSelected>=0&&uint64_t(std::max(0,w.frame))<ui.visualChangedFrame+10;
    if(direction&&!sliding) {
        position=(position+direction+int(available.size()))%int(available.size());
        ui.selected=available[position];
        w.TypingSound(0x000000A9u);
    }
    TypingDrillSelectionVisuals(w);
    if(!ui.error.empty())Text(w,24,448,"DRILL DATA ERROR: "+ui.error.substr(0,70),.4f,0xFFFFB9A8);
    if(buttons&2) {w.front.menuPage=0;w.front.menuRow=1;w.SoundStopAll();w.TypingSound(0x000500A9u);return true;}
    if(confirm&&!sliding) {
        if(ui.selected<13)Begin(w,ui.selected);
        else {ui.view=3;ui.record=0;w.TypingSound(0x000121A9u);BeginTypingDrillRecords(w);}
    }
    return true;
}
void Running(World::Impl& w,uint32_t buttons) {
    auto& ui=w.typingDrill;
    auto& drill=ui.controller;
    if(ui.game) {
        if(buttons&2) {
            const auto phase=ui.game->TypingDrillGame().phase;
            if(phase==TypingDrillGamePhase::Instructions) {
                ui.game.reset();drill.abandon();ui.characters.clear();ui.view=0;w.SoundStopAll();return;
            }
            if(phase==TypingDrillGamePhase::Running)ui.characters+='\x1b';
        }
        WorldInput input;
        input.pressed=buttons&0xc;input.held=input.pressed;
        if(input.pressed&8)input.pressed=input.held=4;
        if(ui.game->Hud().paused) {   // the pause screen (world_typing_pause.cpp): its Resume is the pause toggle again
            const auto result=TypingPauseInput(w);
            if(result==TypingPauseResult::Resume)ui.pauseRequest=true;
        } else TypingPauseReset(w);
        if(ui.pauseRequest){input.pressed=input.held=8;ui.pauseRequest=false;}
        ui.game->SetInput(0,input);ui.game->SetInput(1,{});
        ui.game->PortTypingInput(ui.characters,ui.cancel);
        ui.characters.clear();ui.cancel=false;
        World::Impl* previous=CurrentWorld();
        ui.game->Step();
        SetCurrentWorld(previous);
        w.sounds.insert(w.sounds.end(),ui.game->Sounds().begin(),ui.game->Sounds().end());
        if(!ui.game->Hud().paused) {
            ui.heldDraws=ui.game->Draws();ui.heldSprites=ui.game->Hud().sprites;ui.heldGlyphs=ui.game->Hud().glyphs;
        }
        if(ui.game->Events().error) {
            ui.error=ui.game->Events().errorText;ui.game.reset();drill.abandon();ui.view=0;return;
        }
        if(ui.game->TypingDrillGame().resultsReady) {
            w.PresentTypingDrillGame();
            const bool supplementary=drill.supplementary();
            drill.setOriginalKeyWeights(ui.game->TypingDrillKeyWeights());
            drill.recordOriginalResult(drill.exercise(),ui.game->TypingDrillOutcome(),supplementary);
            // A looped SE still running when the drill ends (the thrown axe in flight, Special Keys 1) belongs to the destroyed
            // drill world and would never get its _OFF id: stop the SE channels, the voice and music are left to the results book.
            w.SoundCall(World::kPlayGameSound,0x80000001u);
            ui.game.reset();ui.view=supplementary?0:2;ui.resultRow=0;
            if(!supplementary)BeginTypingDrillResults(w);
        }
        return;
    }
    // The drill's World is gone (it failed to start): back to the selection.
    drill.abandon();ui.characters.clear();ui.view=0;
}
void Results(World::Impl& w,uint32_t buttons) {
    auto& ui=w.typingDrill;
    switch(TypingDrillResultsFrame(w,buttons)) {
    case TypingDrillBookAction::Name:BeginTypingDrillName(w);ui.view=4;break;
    case TypingDrillBookAction::Supplementary:Begin(w,ui.controller.exercise(),true);break;
    case TypingDrillBookAction::Select:ui.view=0;break;
    default:break;
    }
}
void Records(World::Impl& w,uint32_t buttons) {
    if(TypingDrillRecordsFrame(w,buttons)==TypingDrillBookAction::Select)w.typingDrill.view=0;
}
}

void TypingDrillMenuFrame(World::Impl& w) {
    auto& ui=w.typingDrill;
    ui.controller.setProfilePath(w.cfg.savePath.empty()?std::string{}:w.cfg.savePath+".typing.drill");
    const bool previousReference=w.typingReferenceActive;
    const bool previousTyping=w.cfg.portTyping;
    if(!w.typingReference.Available()) {w.front.menuPage=0;w.front.menuRow=1;return;}   // no TOD data: back to the menu
    w.typingReferenceActive=true;
    w.cfg.portTyping=true;
    if(w.modelLoaded.size()<0x8000)w.modelLoaded.resize(0x8000);
    if(ui.visualView<0) {w.SoundStopAll();w.TypingSound(0x10000027u);}
    if(ui.visualView!=ui.view) {
        ui.visualView=ui.view;ui.visualAge=0;
        if(ui.view==0){ui.visualSelected=-1;ui.visualDescription=false;ui.cursorHeldDirection=ui.cursorHeldTicks=0;}
    }
    else ++ui.visualAge;
    if(w.cfg.portDrillExercise>=0&&ui.view==0&&ui.pendingExercise<0) {  // command-line shortcut (play --drill N)
        TypingSettingsLoadOnce(w);   // the saved language and rules, as the menu entries load them
        ui.controller.setUnlockAll(true);
        Begin(w,w.cfg.portDrillExercise);
        w.cfg.portDrillExercise=-1;
    }
    const uint32_t buttons=ui.pendingExercise>=0?0u:(w.pressed&0xfff)|((w.pressed>>16)&0xfff);
    switch(ui.view) {
    case 1:Running(w,buttons);break;
    case 2:Results(w,buttons);break;
    case 3:Records(w,buttons);break;
    case 4:if(TypingDrillNameFrame(w,buttons))ui.view=2;break;
    default:ui.view=0;OriginalSelection(w,buttons);break;
    }
    if(ui.pendingExercise>=0) {
        const std::string dots(size_t(1+(ui.visualAge/20)%3),'.');
        Text(w,232,428,"LOADING"+dots,.7f,0xFFFFF4E5);
        if(--ui.pendingDelay<=0) {
            const int exercise=ui.pendingExercise;const bool supplementary=ui.pendingSupplementary;
            ui.pendingExercise=-1;
            StartNow(w,exercise,supplementary);
        }
    }
    w.typingReferenceActive=previousReference;
    w.cfg.portTyping=previousTyping;
    w.pressed&=~0xc000c;
}
bool QueueTypingDrillText(World::Impl& w,const std::string& text,bool cancel) {
    if(w.gameMode!=4||w.front.menuPage!=12)return false;
    if(w.typingDrill.view==4) {
        if(cancel)QueueTypingDrillName(w,"\b");
        else QueueTypingDrillName(w,text);
        return true;
    }
    if(w.typingDrill.view==1&&w.typingDrill.controller.running()) {
        if(cancel&&w.typingDrill.game)w.typingDrill.cancel=true;
        else if(cancel)w.typingDrill.controller.cancelWord();
        else for(unsigned char c:text)if(((c>=32&&c<127)||(c==27&&w.typingDrill.game))&&w.typingDrill.characters.size()<256)w.typingDrill.characters+=char(c);
    }
    return true;
}
bool TypingDrillInputActive(const World::Impl& w) {
    return w.gameMode==4&&w.front.menuPage==12&&
        ((w.typingDrill.view==1&&w.typingDrill.controller.running())||TypingDrillNameActive(w));
}
} // namespace game
