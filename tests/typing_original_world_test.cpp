#include "game/world_internal.h"
#include "game/world_typing_original.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace game {
bool StartTypingCoinScreen(World::Impl& world);
bool TypingCoinScreenFrame(World::Impl& world);
}
namespace {
void Require(bool condition,const char* why) {
    if (!condition) {std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1);}
}
void Idle(game::Task&) {}
void Setup(game::World::Impl& world) {
    world.cfg.portTyping=world.cfg.typingOriginal=true;
    world.gameMode=6;world.canShoot=1;world.typingPropsEnabled=true;
    world.runner=std::make_unique<game::EventRunner>(world.mem,world,&world.env,&world.exe);
    world.runner->camera.modeCur=2;
    for (auto& p:world.player) {p.state=5;p.lives=3;}
    world.ResetTyping();
}
game::ActorTask* Prop(game::World::Impl& world,int item) {
    auto* prop=world.NewTask<game::ActorTask>(Idle,0x00468F00);
    game::SpawnRecord record;record.type=0x41;record.params[0]=uint8_t(item);record.params[1]=19;
    world.SetTypingSpawnOrigin(*prop,record);
    prop->viewPos[2]=-10;
    world.RegisterTarget(prop);
    return prop;
}
std::vector<game::ActorTask*> Axes(game::World::Impl& world) {
    game::EnemyTask johnny;johnny.anim.kind=0x13;johnny.variant=7;johnny.target=1;
    johnny.anim.nodes[5].model=0x1ECE;johnny.anim.nodes[5].hit[2]=-10;
    world.SpawnThrownWeapon(johnny,5);world.SpawnThrownWeapon(johnny,5);
    std::vector<game::ActorTask*> axes;
    for (auto* task:world.ts.Live()) if (auto* actor=dynamic_cast<game::ActorTask*>(task->data.get());
        actor && actor->fn==0x0045A4F0) {
        actor->viewPos[2]=-10;world.RegisterTarget(actor);axes.push_back(actor);
    }
    Require(axes.size()==2,"real Johnny throw path creates two registered source axes");
    return axes;
}
void PickupAndPain() {
    game::World::Impl world;Setup(world);
    auto* prop=Prop(world,21);
    Require(prop->typingPickupItem==21 && prop->typingFlags==0x208,  // kind 19 also carries 0x200 (event-camera bypass for the pub door sign)
            "source prop P0 is retained separately from its registered typing flags");
    world.TypingStep();
    Require(world.typing2.prompts().size()==1,"P2 sees the authored source pickup word");
    world.typingCharacters2=world.typing2.prompts().front().text;
    world.TypingStep();
    Require(world.typing.original().slots()[0]==game::TypingOriginalItem::None &&
            world.typing2.original().slots()[0]==game::TypingOriginalItem::PainKiller &&
            prop->typingPickupItem==0 && prop->typingRevision==1,
            "P2 completing a real prop receives its stocked item exactly once with P2 hit ownership");
    Require((prop->flags34&4u) && !(prop->flags34&2u),"the pickup receives the real P2 hit bit");
    world.typingItemKeys[1]=1;world.TypingStep();
    Require(world.typing2.original().invulnerable() && !world.typing.original().invulnerable(),
            "P2 F1 consumes P2's slot and activates only P2 Pain Killer");
    world.PlayerTakeHit(1,0,0);world.PlayerTakeHit(0,0,0);
    Require(world.player[1].lives==3 && world.player[0].lives==2,
            "the native damage path blocks protected P2 and still damages unprotected P1");
    world.typing2.update(15,true);world.PlayerTakeHit(1,0,0);
    Require(world.player[1].lives==2,"native damage resumes after the exact active-time item duration");
}
void OffensiveItems() {
    for (const bool all:{false,true}) {
        game::World::Impl world;Setup(world);
        const auto axes=Axes(world);
        const int item=all?19:20;
        Require(game::TypingOriginalPickup(world,1,item),"authored offensive item enters P2 inventory");
        world.TypingStep();world.typingItemKeys[1]=1;world.TypingStep();
        unsigned hit=0;
        for (const auto* axe:axes) if (axe->typingRevision) {
            ++hit;Require((axe->flags34&4u) && !(axe->flags34&2u) && axe->typingPlayer==1,
                          "offensive item delivers its real native P2 hit through the target adapter");
        }
        Require(hit==(all?2u:1u),"Molotov hits every eligible actor while sulphuric acid hits one");
        Require(world.typing.stats().completedWords==0 && world.typing2.stats().completedWords==0,
                "offensive item hits cannot fabricate typed-word statistics");
    }
    game::World::Impl empty;Setup(empty);
    game::TypingOriginalPickup(empty,0,20);empty.typingItemKeys[0]=1;empty.TypingStep();
    Require(empty.typing.original().slots()[0]==game::TypingOriginalItem::SulphuricAcid,
            "an F-key with no eligible target preserves the stocked offensive item");
}
void OriginalWorldCosmetics(const char* dir,const char* bank) {
    game::World::Impl world;Setup(world);
    Require(world.exe.Load((std::filesystem::path(dir)/"Hod2.exe").string()),"load native skeleton tables");
    std::string error;
    Require(world.typingReference.Load(bank,&error,false),error.c_str());
    world.typingReferenceActive=true;world.residency=true;world.modelLoaded.assign(0x8000,0);
    game::TypingOriginalPickup(world,0,14);
    game::EnemyTask zombie;zombie.anim.kind=0x39;zombie.anim.motion[0]=0x319;
    world.EnemyInitPose(zombie);
    Require(zombie.anim.kind==7,"actual skeleton initializer applies the source zombie-agent costume");
    const int mapped=world.typingReference.NativeEnemyModel(7,1,zombie.anim.nodes[1].model);
    Require(mapped>0 && world.modelLoaded[mapped],"changed costume's actual prepared body model becomes resident");
    game::TypingOriginalPickup(world,0,15);
    game::EnemyTask human;human.anim.kind=0x3A;human.anim.motion[0]=0x322;
    world.EnemyInitPose(human);
    Require(human.anim.kind==0x21,"actual skeleton initializer applies the source civilian-agent costume");
    game::TypingOriginalPickup(world,1,5);
    Require((game::TypingOriginalSharedFlags(world)&0x82)==0x82,
            "world presentation sees the active source Meat and civilian-costume flags across both players");
    game::TypingOriginalPickup(world,1,14);
    Require((game::TypingOriginalSharedFlags(world)&0xC0)==0x40,
            "the other player's later costume pickup replaces the shared previous costume");
    world.hud.menuText.clear();world.hud.menuPanels.clear();
    world.canShoot=1;
    game::TypingOriginalHud(world);
    const int holder=world.typingReference.SourceModel(0x1BA5);
    Require(world.hud.menuPanels.empty() && std::count_if(world.draws.begin(),world.draws.end(),
        [&](const auto& draw){return draw.model==holder;})==8,"two players have four real 3D inventory holders each");
    game::TypingOriginalPickup(world,0,17);world.draws.clear();game::TypingOriginalHud(world);
    const int item=world.typingReference.SourceModel(7084);
    Require(std::any_of(world.draws.begin(),world.draws.end(),[&](const auto& draw){return draw.model==item && draw.world.m[12]<0;}),
            "stocked item uses its original model in P1's inventory");
    {
        // The F-key bank: exactly the stockable ids 17..21 (Gold Tranquilizer, Hand of God, Molotov, Sulphuric Acid,
        // Pain Killer) enter a box and are drawn with their own model; ids 1..16 are immediate and leave it empty.
        constexpr int models[]={7084,7090,7088,7079,7083};
        auto draws=[&](int raw){
            const int id=world.typingReference.SourceModel(raw);
            return std::count_if(world.draws.begin(),world.draws.end(),[&](const auto& d){return d.model==id && d.world.m[12]<0;});
        };
        const auto countStocked=[&](int player){
            const auto& slots=world.TypingController(player).original().slots();
            return std::count_if(slots.begin(),slots.end(),[](auto s){return s!=game::TypingOriginalItem::None;});
        };
        for (int stocked=17;stocked<=21;++stocked) {
            for (int p=0;p<2;++p) world.TypingController(p).original().reset(0);
            world.draws.clear();game::TypingOriginalHud(world);
            Require(countStocked(0)==0 && draws(models[stocked-17])==0,"an empty bank draws no stocked item");
            Require(game::TypingOriginalPickup(world,0,stocked),"stockable item pickup succeeds");
            Require(countStocked(0)==1 && countStocked(1)==0,"stockable item lands in the picker's bank only");
            world.draws.clear();game::TypingOriginalHud(world);
            Require(draws(models[stocked-17])==1,"stockable item is drawn in the bank with its own model");
        }
        for (int immediate=1;immediate<=16;++immediate) {
            for (int p=0;p<2;++p) world.TypingController(p).original().reset(0);
            game::TypingOriginalPickup(world,0,immediate);
            Require(countStocked(0)==0,"immediate pickups (ids 1..16) never occupy a bank box");
        }
    }
    {
        // Arcade of the TOD front (menu entry 0) has no F-key boxes: nothing is stocked or drawn, not even with every coin unlock
        // in the profile; its immediate pickups still work. The Original entry keeps the boxes.
        world.cfg.portFeatures=world.cfg.portTodFront=true;
        for (const bool originalEntry:{false,true}) {
            world.front.todOriginalEntry=originalEntry;
            world.ResetTyping();
            const bool boxes=world.TypingController(0).inventory();
            Require(boxes==originalEntry,"only the Original entry has the F-key inventory");
            Require(game::TypingOriginalPickup(world,0,5),"immediate pickups work in both modes");
            game::TypingOriginalPickup(world,0,19);
            const auto& slots=world.TypingController(0).original().slots();
            Require(std::any_of(slots.begin(),slots.end(),[](auto s){return s!=game::TypingOriginalItem::None;})==originalEntry,
                    "stockable items enter the bank in the Original mode only");
            world.draws.clear();game::TypingOriginalHud(world);
            const int molotov=world.typingReference.SourceModel(7088);
            Require(std::any_of(world.draws.begin(),world.draws.end(),[&](const auto& d){return d.model==molotov;})==originalEntry,
                    "the boxes are drawn in the Original mode only");
        }
        world.cfg.portFeatures=world.cfg.portTodFront=false;world.ResetTyping();
    }
    {
        // The coin screen after a chapter (Todus 0x004A09C0..): Original entry only; the coins, the one unlock scroll, then the hand-over.
        world.cfg.portFeatures=world.cfg.portTodFront=true;
        const auto drawn=[&](int id){
            return std::count_if(world.hudSprites.begin(),world.hudSprites.end(),[&](const auto& d){return d.id==0x4000+id;});
        };
        const auto step=[&](bool enter,int frames){
            for (int i=0;i<frames;++i) {
                world.hudSprites.clear();world.draws.clear();
                world.pressed=enter&&i==0?4u:0u;  // one press, like the keyboard's edge
                game::TypingCoinScreenFrame(world);
            }
        };
        world.front.todOriginalEntry=false;world.ResetTyping();
        world.cfg.eventMode=0;
        Require(!game::StartTypingCoinScreen(world),"Arcade has no coin screen");
        world.front.todOriginalEntry=true;world.ResetTyping();world.cfg.eventMode=0;
        world.TypingController(0).awardOriginalCoins(1,31);
        Require(game::StartTypingCoinScreen(world),"the Original entry shows the coin screen after a chapter");
        auto& screen=world.typingCoinScreen;
        Require(screen.total==5 && screen.gained==5 && screen.fresh==31 && screen.tier==1,"five new coins reach tier 1 (Life x5)");
        step(false,3);
        Require(drawn(0xE20)==1 && drawn(0xDF4)==5 && drawn(0xDFD)==1 && drawn(0xDFE + 5)==1,
                "title CHAPTER 1, five coins and 'You have 5 coin(s)!' are drawn");
        step(true,3);
        Require(screen.state==0,"Enter is ignored during the first 20 ticks");
        step(false,20);step(true,1);step(false,2);
        Require(screen.active && screen.state==2 && drawn(0xE1C)==1 && drawn(0xE1D)==1,"the Life x5 scroll follows");
        step(true,1);
        Require(!screen.active && screen.done && world.stageEndCounter==1,"Enter after the scroll hands over to the chapter select");
        // chapter 2 with five new coins: total 10 = tier 2 (Molotov x 2); a replay of chapter 1 adds nothing and has no scroll
        world.cfg.eventMode=1;world.TypingController(0).awardOriginalCoins(2,31);screen.done=false;
        Require(game::StartTypingCoinScreen(world) && screen.total==10 && screen.tier==2,"ten coins reach tier 2");
        screen.active=false;screen.done=false;
        world.cfg.eventMode=0;world.TypingController(0).awardOriginalCoins(1,31);
        Require(game::StartTypingCoinScreen(world) && screen.gained==0 && screen.tier==0 && screen.earned==31 && screen.fresh==0,
                "a replay shows its earlier coins still, none new, no scroll");
        // player 2 shares player 1's coin table: the unlock prefill (ten coins = two Molotovs) reaches both, P2 earns no coins of its own
        world.TypingController(0).awardOriginalCoins(3,31);world.ResetTyping();
        Require(world.TypingController(0).original().slots()[1]==game::TypingOriginalItem::MolotovCocktail &&
                world.TypingController(1).original().slots()[1]==game::TypingOriginalItem::MolotovCocktail,
                "both players start with the Molotovs the shared coin table unlocked");
        world.front.todOriginalEntry=false;world.ResetTyping();
        Require(world.TypingController(1).original().slots()[1]==game::TypingOriginalItem::None,"Arcade starts with empty boxes for both players");
        world.front.todOriginalEntry=true;
        screen.active=false;world.typingResultsActive=false;
        world.cfg.portFeatures=world.cfg.portTodFront=false;world.front.todOriginalEntry=false;world.ResetTyping();
    }
    world.cfg.typingOriginal=false;world.draws.clear();game::TypingOriginalHud(world);
    Require(world.draws.empty(),"Arcade does not display Original inventory");
    world.cfg.typingOriginal=true;world.flags5900|=0x10;game::TypingOriginalHud(world);
    Require(world.draws.empty(),"cutscenes hide the inventory");
}
}
int main(int argc,char** argv) {
    if (argc<3) {std::fprintf(stderr,"usage: typing_original_world_test <native-game-dir> <prepared-bank>\n");return 2;}
    PickupAndPain();OffensiveItems();OriginalWorldCosmetics(argv[1],argv[2]);
    std::puts("PASS: Original source pickup ownership, function-key effects, native damage, costumes and inventory HUD");
}
