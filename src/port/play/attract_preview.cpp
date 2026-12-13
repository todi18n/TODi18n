#include "play/attract_preview.h"

#include <algorithm>

namespace play {
bool AttractPreview::Step(const std::string& gameDir,bool enabled,int ticks,bool typing) {
    ++soundRevision_;
    sounds_.clear();
    warmupSounds_.clear();
    enabled_=enabled;
    typing_=typing;
    if(typing)return !enabled||StepTyping(gameDir,ticks);
    if(!enabled||failed_)return !failed_;
    if(!world_) {
        auto next=std::make_unique<game::World>();
        if(!next->Load(gameDir,0,&error_)){failed_=true;return false;}
        game::WorldConfig c;
        c.savePath.clear(); c.saveDir=gameDir; c.applySaveSettings=false;
        c.portFeatures=false;
        next->Boot(c);
        next->ForceMode(3,0x10000,0,0);
        world_=std::move(next);
        // Advance past title resource setup so the first menu frame has scenery.
        // This changes only this preview World's RNG, task serials and frame counters.
        for(int i=0;i<90;++i) {
            world_->Step();
            const auto& events=world_->Sounds();
            warmupSounds_.insert(warmupSounds_.end(),events.begin(),events.end());
        }
    }
    for(int i=0;i<std::clamp(ticks,0,8);++i) {
        // Keep the original title -> tutorial -> demo -> story -> title sequence.
        // Its own front end advances / wraps the demo index without menu input.
        world_->Step();
        const auto& events=world_->Sounds();
        sounds_.insert(sounds_.end(),events.begin(),events.end());
    }
    return true;
}

bool AttractPreview::BeginTyping(const std::string& gameDir) {
    const bool warmup=!typingWorld_;
    if(!typingWorld_) {
        auto next=std::make_unique<game::World>();
        if(!next->Load(gameDir,0,&typingError_)){typingFailed_=true;return false;}
        game::WorldConfig c;
        c.savePath.clear();c.saveDir=gameDir;c.applySaveSettings=false;
        c.portFeatures=false;
        c.portTyping=true;c.typingOriginal=true;
        next->Boot(c);
        typingWorld_=std::move(next);
    }
    if(!typingWorld_->StartTypingAttract(typingDemo_,&typingError_)) {
        typingWorld_.reset();typingFailed_=true;return false;
    }
    game::World::SoundEvent stop{};
    stop.kind=game::World::kStopAll;
    auto& out=warmup?warmupSounds_:sounds_;
    out.push_back(stop);
    const auto& initial=typingWorld_->Sounds();
    out.insert(out.end(),initial.begin(),initial.end());
    typingTicks_=0;
    return true;
}

void AttractPreview::TypingTick() {
    auto& w=*typingWorld_;
    game::WorldInput input;
    const auto prompts=w.PortTypingPrompts();
    auto chosen=std::find_if(prompts.begin(),prompts.end(),[](const auto& p){return p.selected&&!p.waiting;});
    if(chosen==prompts.end())chosen=std::find_if(prompts.begin(),prompts.end(),[](const auto& p){return p.projectile&&!p.waiting;});
    if(chosen==prompts.end())chosen=std::find_if(prompts.begin(),prompts.end(),[](const auto& p){return !p.waiting;});
    // The original selects its authored demonstration scripts. Native input
    // plays their actual words at a deterministic ten characters per second.
    if(chosen!=prompts.end()&&typingTicks_%6==0&&chosen->progress<chosen->text.size())
        input.typingText=chosen->text.substr(chosen->progress,1);
    if(w.Hud().player[0].state==4&&typingTicks_%8==0)input.held=input.pressed=8;
    w.SetInput(0,input);w.SetInput(1,{});w.Step();
    ++typingTicks_;
}

bool AttractPreview::StepTyping(const std::string& gameDir,int ticks) {
    if(typingFailed_)return false;
    if(!typingWorld_&&!BeginTyping(gameDir))return false;
    for(int i=0;i<std::clamp(ticks,0,8);++i) {
        // Source English PC table59390C: stage1/scene4, stage2/scene28,
        // stage4/scene5, each1536frames. Never enter the shooting attract cycle.
        if(typingTicks_>=1536||typingWorld_->GameMode()!=6) {
            typingDemo_=(typingDemo_+1)%3;
            if(!BeginTyping(gameDir))return false;
        }
        TypingTick();
        const auto& events=typingWorld_->Sounds();
        sounds_.insert(sounds_.end(),events.begin(),events.end());
        if(typingWorld_->GameMode()!=6) {
            typingDemo_=(typingDemo_+1)%3;
            if(!BeginTyping(gameDir))return false;
        }
    }
    return true;
}
} // namespace play
