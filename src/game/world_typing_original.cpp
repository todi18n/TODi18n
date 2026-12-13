#include <cstdlib>
#include "game/world_typing_original.h"
#include "game/world_internal.h"
#include "game/mstack.h"
#include <algorithm>
#include <string>

namespace game {
namespace {
struct OriginalPickupTask : WTask { int player=0,age=0,delay=0,sprite=-1,model=-1;float scale=.75f,dx=0,dy=0;std::string text; };

// Item id -> sprite of the original's pickup card (one 256x64 sprite per item in tex/scr_tod_itm_*.bin: icon, title and
// effect line on a torn-paper strip). The ids are the English PC sprite ids (typing_reference.bank). Verified against the
// original for 3 Tranquilizer (K), 4 Pendant (F), 6 Genre Dictionary (B) is by name only for the rest: see TOD-DIFFERENCES.md.
// Item id -> icon model (tod_item.bin / tod_item2.bin, plain Tod model ids 0x1BA7..0x1BBB, the identity bank has no +0x4000 namespace): read from Todus.exe, not guessed. The item-indexed
// table at 0x005B5DB8 (stride 12, first word = model id - 0x4000, items 17..21 also a y offset) matches the model list at
// 0x00596AD8; the card sprites are the table at 0x00596A80 (22 words, item 0 first). Item 13 (hamburger) has no model in
// the original, item 16 is the random-item marker. Only the size / offset tweaks below are the port's own.
struct PickupIcon { int model; float scale; float dx = 0, dy = 0; };  // dx, dy: pixels to shift right / down (dx right, dy down) (the model's origin is off-centre)
PickupIcon PickupIconModel(int item) {
    switch (item) {
    case 1: return {0x1BB9, .75f};
    case 2: return {0x1BB1, .75f};   // frog (Todus.exe 0x196AD8 table)
    case 3: return {0x1BBA, 1.0f, 20.f, 2.f};  // pendant: gem on a chain, origin at the hang point (user: necklace with a diamond)
    case 4: return {0x1BAD, .9f};    // diamond
    case 5: return {0x1BB8, .6f, -16.f, 0.f};   // meat (a long skewer: scaled down and moved left so it stays on the card icon slot)
    case 6: return {0x1BAE, .5f};    // blue book: genre dictionary
    case 7: return {0x1BA9, .45f};   // pink syringe
    case 8: return {0x1BAA, .45f};   // yellow syringe
    case 9: return {0x1BA8, .45f};   // tranquilizer
    case 10: return {0x1BB4, .6f};   // excitement pill bottle
    case 11: return {0x1BAF, .5f};   // red book: alien dictionary
    case 12: return {0x1BB3, .6f};   // gold: trophy bust on a pedestal
    case 13: return {-1, .75f};     // hamburger: the table has no model (0), the card alone
    case 14: return {0x1BB7, .75f};  // zombie
    case 15: return {0x1BB6, .75f};  // citizen
    case 17: return {0x1BAC, .45f};  // gold tranquilizer
    case 18: return {0x1BB2, .6f};   // hand of god: golden hand
    case 19: return {0x1BB0, .5f, 0.f, 8.f};   // flaming bottle: molotov
    case 20: return {0x1BA7, .6f};   // sulphuric acid
    case 21: return {0x1BAB, .6f};   // pain killer
    default: return {-1, .75f};
    }
}

int PickupCardSprite(int item) {
    switch (item) {
    case 1: return 0xDAB;   // life
    case 2: return 0xBD9;   // frog
    case 3: return 0xE28;   // pendant +50 pts
    case 4: return 0xBCE;   // diamond +100 pts
    case 5: return 0xDDE;   // meat
    case 6: return 0xB93;   // genre dictionary (category)
    case 7: case 8: case 9: return 0xE4F; // tranquilizer
    case 10: return 0xBE6;  // excitement pill (hustle drink)
    case 11: return 0xBCF;  // alien dictionary (doseigo)
    case 12: return 0xBDB;  // gold
    case 13: return 0xB91;  // hamburger
    case 14: return 0xE6C;  // zombie
    case 15: return 0xBED;  // citizen (jyuunin)
    case 17: return 0xE4F;  // gold tranquilizer (same card as 7..9 in Todus.exe 0x196A80)
    case 18: return 0xBDA;  // hand of god
    case 19: return 0xC1B;  // molotov (kaenbin)
    case 20: return 0xE32;  // sulphuric acid (ryusansui)
    case 21: return 0xBE8;  // pain killer (itamidome)
    default: return -1;
    }
}
void PickupCaption(Task& task) {
    auto& world=*CurrentWorld();
    auto& item=task.As<OriginalPickupTask>();
    if (!world.cfg.portTyping) { world.ts.KillCurrent();return; }
    // Pickups in quick succession queue up (FIFO per player): a card waits until the earlier ones have been shown.
    if (item.delay>0) { --item.delay;return; }
    if (++item.age>120) { world.ts.KillCurrent();return; }
    const bool pair=world.player[0].state==5 && world.player[1].state==5;
    if (item.sprite>=0 && world.typingReferenceActive && world.typingReference.SourceSprite(item.sprite)) {
        // The card stays about two seconds; it fades in and out over its first and last ten frames.
        const float alpha=std::min({1.f,float(item.age)/10.f,float(121-item.age)/10.f});
        const float cx=pair?float(160+320*item.player):320.f;
        // The card sits behind its icon (depth 2 like the challenge reward card, 0x0040ADA0).
        world.TypingSprite(item.sprite,cx,362,std::max(alpha,0.f),2.f,0xA,0x0040B070);
        if (item.model>=0) {
            // The icon turns in view space on the card's left, as the challenge reward's (RewardPresentation).
            const int file=world.typingReference.ModelFile(item.model);
            if (file>=0 && (item.model>=int(world.modelLoaded.size()) || !world.modelLoaded[item.model]))
                world.ProcessRequest({0x52,uint32_t(file)});
            Mat4 matrix=Mat4::Identity();
            mx::Translate(matrix,((cx-320.f)-72.f+item.dx)/world.focal,-(140.f+item.dy)/world.focal,-1);
            mx::RotY(matrix,item.age*364-21840);
            mx::Scale(matrix,item.scale*.03f,item.scale*.03f,item.scale*.03f);
            // hudLayer: with the output-resolution HUD (always on while typing) the card sprite is composited after the scene, so the icon must
            // join it, in submission order, or the card paints over it (Direct3D 11 / SDL_GPU; GLES2 draws everything in one pass).
            if (auto* draw=world.Draw(item.model,matrix,8,1,false,-1,true)) draw->hudLayer=true;
        }
        return;
    }
    world.ts.KillCurrent();   // no card art for this pickup: nothing to show
}
}

uint32_t TypingOriginalSharedFlags(const World::Impl& world) {
    if (!world.cfg.portTyping || !world.cfg.typingOriginal) return 0;
    static const uint32_t forced = []{ const char* e = std::getenv("TOD_FORCE_ITEMFLAGS"); return e ? uint32_t(std::strtoul(e, nullptr, 0)) : 0u; }();  // debug: e.g. 2 = Meat
    return forced|world.TypingController(0).original().sourceFlags()|world.TypingController(1).original().sourceFlags();
}

int TypingOriginalIconModel(int item) { return PickupIconModel(item).model; }

bool TypingOriginalPickup(World::Impl& world,int player,int item) {
    if (!world.cfg.portTyping || !world.cfg.typingOriginal) return false;
    player=std::clamp(player,0,1);
    auto& controller=world.TypingController(player);
    if (std::getenv("TOD_ITEMLOG")) std::fprintf(stderr,"ITEM pickup player %d item %d frame %d slots %d %d %d %d\n",player,item,int(world.frame),int(controller.original().slots()[0]),int(controller.original().slots()[1]),int(controller.original().slots()[2]),int(controller.original().slots()[3]));
    if (item==14 || item==15) {
        // The source costume selection is shared; the most recently collected
        // costume replaces the earlier one even when the other player found it.
        for (int p=0;p<2;++p) world.TypingController(p).original().clearSourceFlags(TypingItemFlag::Costumes);
    }
    std::string text;
    if (controller.collectOriginalItem(item)) {
        if (item>=17) text=std::string(TypingOriginalItemName(static_cast<TypingOriginalItem>(item)))+" STOCKED";
        else {
            switch (item) {
            case 5:text="MEAT";break;
            case 6:text="GENRE DICTIONARY";break;
            case 11:text="ALIEN DICTIONARY";break;
            case 12:text="GOLD";break;
            case 13:text="HAMBURGER";break;
            case 14:text="ZOMBIE";break;
            case 15:text="CITIZEN";break;
                default: break;
            }
        }
    } else if (item==1) {
        auto& actor=world.player[player];
        const auto reward=TypingAddLife(actor.lives);
        actor.lives=int16_t(reward.lives);
        if (reward.basePoints) controller.addBasePoints(reward.basePoints);
        text="LIFE RECOVERY";
    } else if (item==2) {
        // Source54172/5B1B68 gives the frog a zero point award.
        text="FROG";
    } else if (item==3 || item==4) {
        controller.addBasePoints(item==3?50:100);
        text=item==3?"50 POINTS":"100 POINTS";
    } else if (item>=7 && item<=10) {
        constexpr int changes[]={-2,-4,-6,2};
        world.typingSavedRank=world.rank;
        world.typingRankClears+=2;
        controller.original().noteRankEffect();
        world.rank=std::clamp(world.rank+changes[item-7],0,15);
        text=item==10?"EXCITEMENT PILL":"TRANQUILIZER";
    } else return false;
    ++world.typingPickupSerial;
    world.typingPickupItem=item;
    auto* caption=world.NewTask<OriginalPickupTask>(PickupCaption,0x0040B070);
    caption->player=player;caption->delay=world.typingCardTail[player];world.typingCardTail[player]=caption->delay+121;caption->text=std::move(text);caption->sprite=PickupCardSprite(item);{const auto icon=PickupIconModel(item);caption->model=icon.model;caption->scale=icon.scale;caption->dx=icon.dx;caption->dy=icon.dy;}
    world.TypingSound(0x003616A9u);
    return true;
}

void TypingOriginalHud(World::Impl& world) {
    if (!world.cfg.portTyping || !world.cfg.typingOriginal || world.gameMode!=6 || world.paused) return;
    for (int& tail:world.typingCardTail) tail=std::max(tail-1,0);
    if (world.cfg.eventMode==8) return;  // the TOD lesson screens (tutorial) have no item holders
    if (!world.canShoot || (world.flags5900&0x18) || world.typingResultsActive || world.stageResults.shown) return;
    for (int player=0;player<2;++player) {
        if (world.player[player].state!=5) continue;
        const auto& controller=world.TypingController(player);
        if (!controller.inventory()) continue;
        const auto& items=controller.original();
        if (world.typingReferenceActive && world.focal>0) {
            // PC4ACB40/4ACA10: four holders, F-key labels and rotating stocked items.
            constexpr int digits[]={0x1B7F,0x1B81,0x1B83,0x1B84};
            constexpr int models[]={7084,7090,7088,7079,7083};
            constexpr float scales[]={.675f,.75f,.525f,.825f,.9f};
            const float unit=-3.f/world.focal;
            const auto model=[&](int raw,float x,float y,float scale,int yaw) {
                if (raw==0x1B9B||raw==0x1B7F||raw==0x1B81||raw==0x1B83||raw==0x1B84) {  // 0x004AEA86..AAD: 0x004AEB40 clears the specular exponent of these glyphs
                    auto& current=world.modelEdits[raw];
                    if (!current||!current->clearSpecular) {
                        auto edit=current?std::make_shared<ModelEdit>(*current):std::make_shared<ModelEdit>();
                        edit->clearSpecular=true;current=std::move(edit);
                    }
                }
                const int id=world.LoadTypingModel((raw));
                if (!id) return;
                Mat4 matrix=Mat4::Identity();
                mx::Translate(matrix,unit*x,unit*y,-3);
                mx::RotY(matrix,yaw);
                mx::Scale(matrix,.04f*scale,.04f*scale,.04f*scale);
                if (auto* draw=world.Draw(id,matrix,8,-1,false,-1,true)) {
                    draw->fn=0x004ACB40;draw->light.table=false;
                    draw->light.pitch=draw->light.yaw=0x2000;
                    for (float& color:draw->light.color) color=1;
                }
            };
            for (int slot=0;slot<4;++slot) {
                const float x=float(267-slot*40-(player?436:0));
                model(0x1BA5,x,-175,1,0x8000);
                const int item=int(items.slots()[slot])-17;
                if (item>=0 && item<5) model(models[item],x+17,-182,scales[item],world.frameCounter2BAC<<8);
                else {  // the F-key label, 0x004ACB40: twice the size, white (the glyphs are in the flat material list of 0x004AEB40), centred on the holder
                    model(0x1B9B,x+22,-183.5f,2,0);model(digits[slot],x+10,-183.5f,2,0);
                }
            }
            continue;
        }
    }
}
}
