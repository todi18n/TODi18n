#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

#include "game/tod_tables.h"
#include "game/mstack.h"
#include "game/shoot_camera.h"
#include "game/typing_names.h"
#include "game/typing_profile.h"
#include "game/typing_book_leaves.h"
#include "game/typing_report.h"
#include "game/credits_roll.h"
#include "game/typing_score_ui.h"
#include "game/world_tod_menu.h"
#include "game/world_internal.h"
#include "game/world_modes.h"
#include "game/world_typing_drill_name.h"

namespace game {
namespace {
using Piece=std::array<uint32_t,9>;
#include "game/typing_report_layout.inc"
#include "game/typing_ranking_header.inc"
#include "game/typing_result2p_layout.inc"
float F(uint32_t bits) { return std::bit_cast<float>(bits); }
struct ReportTask : WTask {
    TypingFinalEvaluation evaluation;
    // Both agents played (Tod_e 0x47DA69: kind 3): AGENT 1 / AGENT 2 side by side, no name entry, a second spread with the chapters
    TypingFinalEvaluation evaluation2;
    bool two=false;
    int spread=0;          // 0 = the report spread, 1 = the chapter result spread (0x5E48A8 list: pages 8/9 then 6/7)
    float flip=-1;         // progress of the leaf that turns from spread 0 to spread 1, -1 = none
    int phase=0, age=0, wait=0;
    int entry=0, nameState=0, entryFrames=0;
    std::string name, text;
    std::unique_ptr<TypingScoreUi> scoreUi;
    // Boss mode result page (Typing of the Dead): the boss, the rank of this run in its time table (-1: not in the top ten)
    bool cleared=false;  // the ending report: no game-over scene after it
    bool boss=false;
    int bossIndex=0, bossRank=-1, bossTime=0, bossState=0;   // state: 0 page opens, 1 waits for Enter / name, 2 page closes
    std::array<int,10> bossTimes{};
};
void IdleReport(Task&) {}
void BookLight(World::Impl& world,WorldDraw& draw,float brightness) {
    // Source4C1A80/4C1BB0's white headlight acts in model-view space. The
    // port draws view-space models through inverse(camera), so rotate that
    // direction with them instead of inheriting the last stage's world light.
    draw.light.table=false; draw.light.intensity=1;
    for (float& color:draw.light.color) color=brightness;
    DirToAngles(world.cam.inverse.m[8],world.cam.inverse.m[9],world.cam.inverse.m[10],
                &draw.light.pitch,&draw.light.yaw);
}
ReportTask* Report(World::Impl& world) {
    for (Task* task:world.ts.Live())
        if (task->alive) if (auto* report=dynamic_cast<ReportTask*>(task->data.get())) return report;
    return nullptr;
}
void Submit(World::Impl& world,const Piece& piece,int index,float alpha) {
    const size_t before=world.hudSprites.size();
    world.TypingSprite(0xE29,float(int32_t(piece[0])),float(int32_t(piece[1])),alpha,
                      30.200000762939453f-float(index)*.000009999999747378752f,5,0x004A19F0);
    if (world.hudSprites.size()==before) return;
    auto& draw=world.hudSprites.back();
    draw.sx=F(piece[6]); draw.sy=F(piece[7]); draw.atlas=true;
    draw.uv[0]=F(piece[2]); draw.uv[1]=1-F(piece[5]);
    draw.uv[2]=F(piece[4]); draw.uv[3]=1-F(piece[3]);
}
struct Layout {
    std::array<Piece,kReport.size()> pieces=kReport;
    std::array<bool,kReport.size()> visible{};
    template<size_t N> void link(int at,const std::array<Piece,N>& font,unsigned glyph) {
        if (at<0 || at>=int(pieces.size()) || glyph>=font.size()) return;
        std::copy(font[glyph].begin()+2,font[glyph].end(),pieces[at].begin()+2);
        visible[at]=true;
    }
    template<size_t N> void number(int at,int digits,uint64_t value,const std::array<Piece,N>& font,bool zeroes=false) {
        for (int i=digits-1;i>=0;--i) {
            link(at+i,font,unsigned(value%10));
            visible[at+i]=zeroes || i==digits-1 || value!=0;
            value/=10;
        }
    }
};
int Model(World::Impl& world,int raw) {
    const int model=raw;
    if (model<=0) return 0;
    if (model>=int(world.modelLoaded.size()) || !world.modelLoaded[model]) {
        int file=world.typingReference.ModelFile(model);
        if (file<0 && model<9285) file=world.exe.S16(tod::kModelToPolfile+uint32_t(model)*2);
        if (file>=0) world.ProcessRequest({0x52,uint32_t(file)});
    }
    return model;
}
void Page(World::Impl& world,int raw,int angle,float brightness) {
    const int model=Model(world,raw);
    if (model<=0) return;
    Mat4 matrix=Mat4::Identity();
    mx::Translate(matrix,0,0,-17);
    mx::RotY(matrix,angle);
    if (auto* draw=world.Draw(model,matrix,8,-1,false,-1,true)) {
        draw->fn=0x00497820;
        BookLight(world,*draw,brightness);
    }
}
void Graph(World::Impl& world,const TypingFinalEvaluation& evaluation,float alpha,int side=0) {
    // Source4A2A00: the model is 0x156C + the record's player, the book x comes from the side (0x5E4924: -2.304 / 2.376)
    const int model=Model(world,0x156C+(side ? evaluation.player : 0));
    if (model<=0) return;
    // Source4A2A00's inline vertices are mapped through5E490C/5E491C.
    // References9/12/14 share earlier vertices and are not independent edits.
    constexpr int points[] = {1,0,2,0,1,3,1,4,3,5,4,2};
    constexpr int grade[] = {4,0,5,3,1,2};
    constexpr int xy[][2] = {{5400,-7440},{0,0},{-5400,-7440},{8640,2760},{0,9120},{-8640,2760}};
    auto edit=std::make_shared<ModelEdit>();
    for (int i=0;i<12;++i) {
        const int point=points[i];
        const float span=grade[point]==0 ? 1.f : float(5-std::min(4,int(evaluation.grades[grade[point]-1])))*.2f;
        ModelEdit::Vertex vertex;
        vertex.index=i;
        vertex.pos[0]=float(xy[point][0])*span*.00009999999747378752f;
        vertex.pos[0]=std::bit_cast<float>(std::bit_cast<uint32_t>(vertex.pos[0])|1u);
        vertex.pos[1]=float(xy[point][1])*span*.00009999999747378752f;
        edit->vertices.push_back(vertex);
    }
    Mat4 matrix=Mat4::Identity();
    mx::Translate(matrix,side ? 2.376f : -2.304f,.048f,-10);
    mx::Scale(matrix,alpha,alpha,alpha);
    if (auto* draw=world.Draw(model,matrix,8,alpha,false,-1,true)) {
        draw->edit=std::move(edit); draw->fn=0x004A2A00;
        BookLight(world,*draw,1);
    }
}
// rank >= 0: the page of the Rankings book (0x004A19F0 with a record): the banner moves to the right-hand page (x 406) and
// the sprites sit at the Rankings book's depth (30.2, in front of the paper); rank < 0: the end-of-run report.
void Contents(World::Impl& world,const TypingFinalEvaluation& evaluation,float alpha,int rank=-1) {
    if (alpha<=0) return;
    const float depth=rank>=0 ? 30.f : 0.f;
    constexpr Piece dcMode={0x27,0x50,0x3f440000,0x3b7ffbce,0x3f697ffa,0x3d07ffde,0x3e160419,0x3cf0068e,0x10000};
    constexpr Piece acMode={0x27,0x50,0x3f440000,0x3d200086,0x3f697ffa,0x3d8bffce,0x3e160419,0x3cf0068e,0x10000};
    // Source497CC5 and497D3B: mode caption and AGENT1 RESULT REPORT heading.
    if (rank<0) Submit(world,evaluation.originalMode ? dcMode : acMode,0,alpha);
    world.TypingSprite(evaluation.player ? 0xAC5 : 0xAC4,rank>=0 ? 406.f : 106.f,34,alpha,.2f+depth,5,0x00497D3B);
    Layout layout;
    for (int i=0;i<5;++i) layout.link(84+i,kGrades,std::min(4u,unsigned(evaluation.grades[i])));
    uint64_t reward=uint64_t(evaluation.skillPoints)*100;
    if (reward>=1000000) {
        layout.number(90,3,reward/1000000,kRewardDigits);
        layout.visible[93]=true;
        layout.number(94,3,(reward/1000)%1000,kRewardDigits,true);
        layout.visible[97]=true;
        layout.number(98,3,reward%1000,kRewardDigits,true);
    } else if (reward>=1000) {
        layout.number(94,3,reward/1000,kRewardDigits);
        layout.visible[97]=true;
        layout.number(98,3,reward%1000,kRewardDigits,true);
    } else layout.number(98,3,reward,kRewardDigits);
    int first=90;
    while (first<101 && !layout.visible[first]) ++first;
    layout.pieces[89][0]=uint32_t(int32_t(layout.pieces[first][0])-19);
    layout.visible[89]=layout.visible[101]=layout.visible[102]=layout.visible[105]=true;
    const unsigned packed=TypingPackedProficiency(evaluation.proficiency);
    layout.link(103,kProficiency,(packed>>4)+1);
    if (packed&15) layout.link(104,kProficiency,(packed&15)+6);
    layout.number(106,3,evaluation.proficiency,kSpeedDigits);
    for (int chapter=0;chapter<6;++chapter) {
        const auto& record=evaluation.chapters[chapter];
        if (record.status!=1) {
            const auto& piece=record.status==2 ? kGameOver[17+chapter] : kNoClear[17+chapter];
            Submit(world,piece,17+chapter,alpha);
            continue;
        }
        const int at=chapter*14;
        // Source4A2920 right-aligns the four score digits against the ordinal.
        const int startX=int32_t(layout.pieces[at+5][0]);
        for (int i=0;i<5;++i) layout.pieces[at+i][0]=uint32_t(startX+i*12);
        layout.number(at,4,std::min<unsigned>(9999,record.points),kChapterDigits);
        layout.visible[at+4]=true;
        layout.number(at+10,3,record.ordinal,kChapterDigits);
        layout.link(at+13,kChapterDigits,record.ordinal<=3 ? 12+record.ordinal : 16);
    }
    for (size_t i=0;i<layout.pieces.size();++i) if (layout.visible[i]) Submit(world,layout.pieces[i],int(i),alpha);
    const size_t before=world.hudSprites.size();
    world.TypingSprite(2,268,76,alpha,.2f+depth,0xA,0x004A25E0);
    if (world.hudSprites.size()!=before) { world.hudSprites.back().sx=.288f; world.hudSprites.back().sy=.36f; }
    const size_t label=world.hudSprites.size();
    world.TypingSprite(0xE2A,244,40,alpha,.1f+depth,0xA,0x004A25E0);
    if (world.hudSprites.size()!=label) world.hudSprites.back().sx=world.hudSprites.back().sy=.3f;
    Graph(world,evaluation,alpha);
}

// Two agents (Tod_e 0x4A1BA0, reached from 0x47E1DF when the report kind 0x813930 is 3): both pages of a spread in one call.
// Spread 0 = the report (0x4A2700 with base side*25 into 0x5D3BC4, the radar 0x4A2A00 per side), spread 1 = the chapter lines
// (0x4A2920 into 0x5D349C, line (chapter + 6 * side) * 14, the no clear / game over lines of 0x5D051C / 0x5D034C). The AGENT 1 / 2
// headings (0xAC4 at 106, 0xAC5 at 406) and the AC mode caption come from the book function 0x4978F0 and stay on both spreads.
struct Layout2 {
    std::vector<Piece> pieces;
    std::vector<bool> visible;
    template<size_t N> explicit Layout2(const std::array<Piece,N>& source) : pieces(source.begin(),source.end()), visible(N,false) {}
    template<size_t N> void link(int at,const std::array<Piece,N>& font,unsigned glyph) {
        if (at<0 || at>=int(pieces.size()) || glyph>=font.size()) return;
        std::copy(font[glyph].begin()+2,font[glyph].end(),pieces[at].begin()+2);
        visible[at]=true;
    }
    template<size_t N> void number(int at,int digits,uint64_t value,const std::array<Piece,N>& font,bool zeroes=false) {
        for (int i=digits-1;i>=0;--i) {
            link(at+i,font,unsigned(value%10));
            visible[at+i]=zeroes || i==digits-1 || value!=0;
            value/=10;
        }
    }
};
void ReportSide(World::Impl& world,const TypingFinalEvaluation& evaluation,int side,float alpha,Layout2& layout) {
    const int base=side*25;
    for (int i=0;i<5;++i) layout.link(base+i,kGrades,std::min(4u,unsigned(evaluation.grades[i])));
    uint64_t reward=uint64_t(evaluation.skillPoints)*100;
    if (reward>=1000000) {
        layout.number(base+6,3,reward/1000000,kRewardDigits);
        layout.visible[base+9]=true;
        layout.number(base+10,3,(reward/1000)%1000,kRewardDigits,true);
        layout.visible[base+13]=true;
        layout.number(base+14,3,reward%1000,kRewardDigits,true);
    } else if (reward>=1000) {
        layout.number(base+10,3,reward/1000,kRewardDigits);
        layout.visible[base+13]=true;
        layout.number(base+14,3,reward%1000,kRewardDigits,true);
    } else layout.number(base+14,3,reward,kRewardDigits);
    int first=base+6;
    while (first<base+17 && !layout.visible[first]) ++first;
    layout.pieces[base+5][0]=uint32_t(int32_t(layout.pieces[first][0])-19);
    layout.visible[base+5]=layout.visible[base+17]=layout.visible[base+18]=layout.visible[base+21]=true;
    const unsigned packed=TypingPackedProficiency(evaluation.proficiency);
    layout.link(base+19,kProficiency,(packed>>4)+1);
    if (packed&15) layout.link(base+20,kProficiency,(packed&15)+6);
    layout.number(base+22,3,evaluation.proficiency,kSpeedDigits);
    (void)world; (void)alpha;
}
void ContentsTwo(World::Impl& world,const ReportTask& report,float alpha,int spread) {
    if (alpha<=0) return;
    constexpr Piece dcMode={0x27,0x50,0x3f440000,0x3b7ffbce,0x3f697ffa,0x3d07ffde,0x3e160419,0x3cf0068e,0x10000};
    constexpr Piece acMode={0x27,0x50,0x3f440000,0x3d200086,0x3f697ffa,0x3d8bffce,0x3e160419,0x3cf0068e,0x10000};
    Submit(world,report.evaluation.originalMode ? dcMode : acMode,0,alpha);                   // 0x497CC5 / 0x497CCA
    world.TypingSprite(0xAC4,106,34,alpha,.2f,5,0x00497D3B);                                  // AGENT 1 RESULT REPORT
    world.TypingSprite(0xAC5,406,34,alpha,.2f,5,0x00497DED);                                  // AGENT 2 RESULT REPORT
    const TypingFinalEvaluation* agents[2]={&report.evaluation,&report.evaluation2};
    Layout2 pageLayout(kReport2P), chapterLayout(kChapters2P);
    for (int side=0;side<2;++side) {
        const auto& evaluation=*agents[side];
        const float x=300.f*float(side);
        {   // 0x4A25E0(2 + side, side): the photo with its clip
            const size_t before=world.hudSprites.size();
            world.TypingSprite(2+side,268+x,76,alpha,.2f,0xA,0x004A25E0);
            if (world.hudSprites.size()!=before) { world.hudSprites.back().sx=.288f; world.hudSprites.back().sy=.36f; }
            const size_t label=world.hudSprites.size();
            world.TypingSprite(0xE2A,244+x,40,alpha,.1f,0xA,0x004A25E0);
            if (world.hudSprites.size()!=label) world.hudSprites.back().sx=world.hudSprites.back().sy=.3f;
        }
        if (spread==0) {
            ReportSide(world,evaluation,side,alpha,pageLayout);
            Graph(world,evaluation,alpha,side);
        } else {
            for (int chapter=0;chapter<6;++chapter) {
                const auto& record=evaluation.chapters[chapter];
                const int line=chapter+6*side;
                if (record.status!=1) {
                    const auto& piece=record.status==2 ? kGameOver2P[line] : kNoClear2P[line];
                    Submit(world,piece,line,alpha);
                    continue;
                }
                const int at=line*14;
                const int startX=int32_t(chapterLayout.pieces[at+5][0]);
                for (int i=0;i<5;++i) chapterLayout.pieces[at+i][0]=uint32_t(startX+i*12);
                chapterLayout.number(at,4,std::min<unsigned>(9999,record.points),kChapterDigits);
                chapterLayout.visible[at+4]=true;
                chapterLayout.number(at+10,3,record.ordinal,kChapterDigits);
                chapterLayout.link(at+13,kChapterDigits,record.ordinal<=3 ? 12+record.ordinal : 16);
            }
        }
    }
    const auto& layout=spread==0 ? pageLayout : chapterLayout;
    for (size_t i=0;i<layout.pieces.size();++i) if (layout.visible[i]) Submit(world,layout.pieces[i],int(i),alpha);
}

// ---- Boss mode result page: "BOSS MODE RESULT" book page of the original (2026-11-05, measured against its screenshot).
// Glyphs come from the book atlas (sprite 0xE29, 512x512): boxes are {x0, y0, x1, y1} in atlas pixels (top-down).
struct AtlasBox { int x0,y0,x1,y1; int w() const { return x1-x0+1; } int h() const { return y1-y0+1; } };
constexpr AtlasBox kMidDigit[10]={{379,321,388,333},{396,321,403,333},{411,321,419,333},{427,321,435,333},{443,321,451,333},
    {459,321,466,333},{475,321,483,333},{492,321,500,333},{380,341,388,353},{395,341,403,353}};
constexpr AtlasBox kBigDigit[10]={{4,481,22,507},{33,481,47,507},{56,481,74,507},{82,481,100,507},{108,481,126,507},
    {135,481,152,507},{160,481,178,507},{186,481,204,507},{212,481,230,507},{239,481,256,507}};
constexpr AtlasBox kMidSuffix[4]={{379,386,394,398},{409,384,431,398},{439,384,457,398},{469,384,488,398}};    // st nd rd th
constexpr AtlasBox kBigSuffix[4]={{264,483,291,507},{313,480,354,507},{362,480,399,507},{411,480,444,507}};
constexpr AtlasBox kSmallM={60,434,74,443}, kSmallS={80,434,91,443};                                       // "m," "s,"
constexpr AtlasBox kBossModeResult={298,178,490,190}, kNameEntry={298,210,424,226}, kPressEnter={12,217,192,238};
constexpr int kBossTitleSprite[10]={0xAD2,0xAD0,0xAD1,0xAE1,0xAE2,0xADF,0xAE0,0xAD3,0xACD,0xACE};
constexpr int kBossPortraitSprite[10]={0xA9C,0xA9D,0xA9D,0xA9E,0xA9E,0xA9F,0xA9F,0xAA0,0xAA1,0xAA2};
void AtlasAt(World::Impl& world,const AtlasBox& b,int x,int y,float alpha,int index) {
    Piece piece={uint32_t(x),uint32_t(y),std::bit_cast<uint32_t>(float(b.x0)/512),std::bit_cast<uint32_t>(float(b.y0)/512),
                 std::bit_cast<uint32_t>(float(b.x1+1)/512),std::bit_cast<uint32_t>(float(b.y1+1)/512),
                 std::bit_cast<uint32_t>(float(b.w())/512),std::bit_cast<uint32_t>(float(b.h())/512),0x10000};
    Submit(world,piece,index,alpha);
}
// a digit centred on cx (the original centres the glyphs of a column)
void AtlasCentred(World::Impl& world,const AtlasBox& b,float cx,int y,float alpha,int index) {
    AtlasAt(world,b,int(std::lround(cx-float(b.w())/2)),y,alpha,index);
}
void BossTime(World::Impl& world,int frames,float alpha,int& index,bool big,float rowTop) {
    const int f=std::max(0,frames);
    const int mins=std::min(9,f/3600), secs=(f%3600)/60, cs=((f%60)*100)/60;
    const auto& D=big ? kBigDigit : kMidDigit;
    if (big) {
        AtlasCentred(world,D[mins],155.5f,226,alpha,index++);
        AtlasAt(world,kSmallM,168,244,alpha,index++);
        AtlasCentred(world,D[secs/10],197.0f,226,alpha,index++);
        AtlasCentred(world,D[secs%10],218.5f,226,alpha,index++);
        AtlasAt(world,kSmallS,233,244,alpha,index++);
        AtlasCentred(world,D[cs/10],260.5f,226,alpha,index++);
        AtlasCentred(world,D[cs%10],281.5f,226,alpha,index++);
    } else {
        const int y=int(rowTop);
        AtlasCentred(world,D[mins],416.5f,y,alpha,index++);
        AtlasAt(world,kSmallM,422,y+5,alpha,index++);
        AtlasCentred(world,D[secs/10],443.5f,y,alpha,index++);
        AtlasCentred(world,D[secs%10],455.8f,y,alpha,index++);
        AtlasAt(world,kSmallS,462,y+5,alpha,index++);
        AtlasCentred(world,D[cs/10],483.0f,y,alpha,index++);
        AtlasCentred(world,D[cs%10],495.0f,y,alpha,index++);
    }
}
// ordinal "3rd" / "10th": digits in front of the suffix; big: right-aligned at x 286 on the left page, mid: the table rows
void BossOrdinal(World::Impl& world,int number,float alpha,int& index,bool big,float rowTop) {
    const int suffix=(number%10==1 && number!=11) ? 0 : (number%10==2 && number!=12) ? 1 : (number%10==3 && number!=13) ? 2 : 3;
    const int ds[2]={number>=10 ? number/10 : -1,number%10};
    if (big) {
        const AtlasBox& s=kBigSuffix[suffix];
        int x=287-s.w();
        AtlasAt(world,s,x,199-s.h(),alpha,index++);
        for (int i=1;i>=0;--i) {
            if (ds[i]<0) continue;
            const AtlasBox& d=kBigDigit[ds[i]];
            x-=3+d.w();
            AtlasAt(world,d,x,172,alpha,index++);
        }
    } else {
        const int y=int(rowTop);
        const bool two=ds[0]>=0;
        if (two) AtlasCentred(world,kMidDigit[ds[0]],346.0f,y+3,alpha,index++);
        AtlasCentred(world,kMidDigit[ds[1]],two ? 355.5f : 346.7f,y+3,alpha,index++);
        const AtlasBox& s=kMidSuffix[suffix];
        AtlasAt(world,s,two ? 361 : 352,y+14-s.h(),alpha,index++);
    }
}
// one character of the typed name (cells of the atlas' letter grid, pitch 19)
bool AtlasLetter(unsigned char c,AtlasBox& out) {
    int col=0,row=0,x0=200,y0=2;
    if (c>='A' && c<='Z') { col=(c-'A')%5; row=(c-'A')/5; }
    else if (c>='a' && c<='z') { col=(c-'a')%5; row=(c-'a')/5; y0=116; }
    else if (c>='0' && c<='9') { col=(c-'0')%5; row=(c-'0')/5; x0=298; y0=40; }
    else return false;
    out={x0+19*col,y0+19*row,x0+19*col+18,y0+19*row+17};
    return true;
}
void BossContents(World::Impl& world,const ReportTask& report,float alpha) {
    if (alpha<=0) return;
    constexpr Piece dcMode={0x27,0x50,0x3f440000,0x3b7ffbce,0x3f697ffa,0x3d07ffde,0x3e160419,0x3cf0068e,0x10000};
    Submit(world,dcMode,0,alpha);
    int index=1;
    world.TypingSprite(0xAC3,106,35,alpha,.2f,5,0x00497D3B);                   // AGENT RANKING REPORT
    const int b=std::clamp(report.bossIndex,0,9);
    world.TypingSprite(kBossTitleSprite[b],361,35,alpha,.2f,5,0x004A25E0);     // <BOSS> RESULT RANKING
    {
        const size_t before=world.hudSprites.size();
        world.TypingSprite(kBossPortraitSprite[b],512,31,alpha,.2f,5,0x004A25E0);
        if (world.hudSprites.size()!=before) world.hudSprites.back().sx=world.hudSprites.back().sy=.75f;
    }
    AtlasAt(world,kBossModeResult,42,135,alpha,index++);
    world.TypingSprite(0xE2E,49,158,alpha,.2f,5,0x004A25E0);                   // RANKING
    world.TypingSprite(0xE30,49,209,alpha,.2f,5,0x004A25E0);                   // RESULT
    world.TypingSprite(0xE2F,49,262,alpha,.2f,5,0x004A25E0);                   // SEGA TYPING PROFICIENCY
    AtlasAt(world,kPressEnter,124,416,alpha,index++);
    if (report.bossRank>=0) {
        BossOrdinal(world,report.bossRank+1,alpha,index,true,0);
        AtlasAt(world,kNameEntry,41,332,alpha,index++);
        const size_t before=world.hudSprites.size();
        world.TypingSprite(0xE2D,40,352,alpha,.2f,5,0x004A25E0);               // the name field
        if (world.hudSprites.size()!=before) { world.hudSprites.back().sx=.658f; world.hudSprites.back().sy=1.3f; }
        const auto cells=NameCodepoints(report.name);
        for (size_t i=0;i<cells.size();++i) {
            AtlasBox g;
            if (cells[i]<128) { if (AtlasLetter(static_cast<unsigned char>(cells[i]),g)) AtlasAt(world,g,48+int(i)*19,358,alpha,index++); }
            else NameAtlasGlyph(world,cells[i],48.f+float(i)*19.f,358.f,17.f,
                                (uint32_t(std::clamp(alpha,0.f,1.f)*255.f+.5f)<<24)|0x00334455u,18.f);
        }
    } else {
        // not among the best ten: the time alone, without a rank
    }
    BossTime(world,report.bossTime,alpha,index,true,0);
    for (int r=0;r<10;++r) {
        const float top=151.f+30.f*float(r);
        BossOrdinal(world,r+1,alpha,index,false,top);
        BossTime(world,report.bossTimes[r],alpha,index,false,top);
    }
}
void Draw(World::Impl& world,const ReportTask& report,float turn) {
    // two agents: the page list 0x5E48A8 shows the pages 8 / 9 (0x156F / 0x1570 through the table 0x5880A4), then 6 / 7 (0x156A / 0x156B)
    const int pageL=report.boss ? 0x156E : report.two ? (report.spread ? 0x156A : 0x156F) : 0x156F;
    const int pageR=report.boss ? 0x1569 : report.two ? (report.spread ? 0x156B : 0x1570) : 0x156B;
    const float brightness=turn<.5f ? turn*2 : turn>2.5f ? (3-turn)*2 : 1;
    auto page=[&](int model,int angle) { Page(world,model,angle,brightness); };
    Page(world,0x2A5,turn<.5f ? int(turn*-65536.f) : -0x8000,std::max(0.f,brightness));
    const int rightAngle=turn>2.5f ? int((3-turn)*65536.f) : 0x8000;
    // Closing (turn > 2.5): the back cover swings over from the right and, drawn last, lies on top of the left page.
    if (turn<=2.5f) Page(world,0x2A6,rightAngle,std::max(0.f,brightness));
    if (turn<1) {
        // Opening: the leaves turn from the right pile onto the left one and stay there once landed.
        BookOpeningLeaves(page,turn,pageR,pageL);
        Page(world,pageR,0x8000,brightness);
    } else if (turn<2) {
        if (report.two && report.flip>=0 && report.flip<1) {
            // the right leaf of the first spread turns onto the left (the mesh switch at 36 % flips its facing), the second spread's right page lies below
            Page(world,0x156F,0x8000,brightness);
            Page(world,0x156B,0x8000,brightness);
            BookLeaf(page,report.flip,0x1570,0x156A);
        } else {
            Page(world,pageL,0x8000,brightness);
            Page(world,pageR,0x8000,brightness);
        }
    } else {
        // Closing: the leaves riffle from the right pile onto the left one; the right page stays until the last has left.
        BookClosingLeaves(page,turn-2,pageR,pageL);
        if (turn-2<.4f) Page(world,pageR,0x8000,brightness);
        Page(world,pageL,0x8000,brightness);
        if (turn>2.5f) Page(world,0x2A6,rightAngle,std::max(0.f,brightness));
    }
    const float alpha=turn<1 ? std::clamp((turn-.85f)*6.666666507720947f,0.f,1.f) :
                      turn>=2 ? std::clamp(1-(turn-2)*6.666666507720947f,0.f,1.f) : 1;
    if (report.boss) BossContents(world,report,alpha);
    else if (report.two) {
        // during the flip the first spread's text stays until the page index changes (0x47DFC0: age 0x1E), then the second one shows
        ContentsTwo(world,report,report.flip>=0 && report.flip<1 ? (report.spread==0 ? 1.f : 0.f) : alpha,report.spread);
    }
    else Contents(world,report.evaluation,alpha);
}

void PopupSprite(World::Impl& world,int id,float x,float y,float depth,float sx=1,float sy=1,
                 float alpha=1,uint32_t flags=5) {
    const size_t before=world.hudSprites.size();
    world.TypingSprite(id,x,y,alpha,depth,flags,0x00498250);
    if (world.hudSprites.size()!=before) { world.hudSprites.back().sx=sx; world.hudSprites.back().sy=sy; }
}
void NameGlyph(World::Impl& world,char32_t character,int index,float alpha) {
    const float x=320+world.focal*(float(index)*.11599999666213989f-.2200000137090683f)/3;
    const float y=240-world.focal*.04399999976158142f/3;
    if (character>=128) {   // beyond ASCII: the name atlas, in the ink colour of the name font
        const float pixels=world.focal*.15f/3;
        NameAtlasGlyph(world,character,x-pixels*.5f,y-pixels*.5f,pixels,
                       (uint32_t(std::clamp(alpha,0.f,1.f)*255.f+.5f)<<24)|0x00343459u);
        return;
    }
    if (character<32 || character>127) return;
    const int slot=character-32;
    const size_t before=world.hudSprites.size();
    const float a=8000.f/(8000.f-.5f),z=a-.5f*a/3;
    world.TypingSprite(0xF74+slot,x,y,alpha,.9f/(1-z),0x200Au,0x00498578);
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
void DrawName(World::Impl& world,const std::string& name,int nameState,int rank,bool chapter) {
    // Source498250: original modal backdrop, panel and editing/confirmation art.
    PopupSprite(world,0xE36,0,0,30.185001f,80,60,.5f);
    PopupSprite(world,0xBC6,320,240,10.185001f,1,1,1,0xA);
    PopupSprite(world,0xBC7,192,237,10.183f);
    if (nameState) {
        PopupSprite(world,0xBCA,192,187,10.183f);
        PopupSprite(world,0xBCD,289,242,10.183f);
        PopupSprite(world,0xBC9,288,268,10.183f);
        PopupSprite(world,0xBCC,258,nameState==1 ? 243.f : 270.f,10.184f);
    } else {
        PopupSprite(world,0xBC8,192,178,10.183f);
        // 0x498250: flag 2 (the final report) = PLAYER RANKING 0xBCB, flag 4 (chapter ranking, 0x491AA1 sets 0xD) = 0xBBD;
        // the ordinal (1ST, 2ND ..) is sprite 0xBB2 + the rank
        PopupSprite(world,chapter ? 0xBBD : 0xBCB,192,277,10.183f);
        PopupSprite(world,0xBBC,256,254,10.183f);
        PopupSprite(world,0xBB2+std::clamp(rank,0,9),357,261,10.183f);
    }
    const auto cells=NameCodepoints(name);
    for (size_t i=0;i<cells.size();++i) NameGlyph(world,cells[i],int(i),1);
    if (!nameState && cells.size()<5) {
        const int pulse=std::abs(20-int(world.frameCounter2BAC%40));
        NameGlyph(world,'_',int(cells.size()),.1899999976158142f+float(pulse)*.04f);
    }
}
void NameFrame(World::Impl& world,ReportTask& report) {
    const bool enter=(world.pressed&0x80008u)!=0 || report.text.find('\r')!=std::string::npos;
    const bool escape=report.text.find('\x1b')!=std::string::npos;
    if (report.nameState) {
        if (world.pressed&0x00500050u) { report.nameState=1; world.TypingSound(0x003E16A9u); }
        if (world.pressed&0x00A000A0u) { report.nameState=2; world.TypingSound(0x003E16A9u); }
        if (escape || (enter && report.nameState==2)) {
            report.nameState=0;
            world.TypingSound(0x000500A9u);
        } else if (enter) {
            world.typing.storeFinal(report.evaluation,report.name);
            report.evaluation.name={};
            std::copy(report.name.begin(),report.name.end(),report.evaluation.name.begin());
            report.entry=2; report.entryFrames=0;
            world.TypingSound(0x003016A9u);
        }
    } else {
        NameEdit(report.name,report.text,5,[&] { world.TypingSound(0x000836A9u); },[&] { world.TypingSound(0x000936A9u); });
        if (enter) { report.nameState=2; world.TypingSound(0x003E16A9u); }
    }
    report.text.clear();
    DrawName(world,report.name,report.nameState,world.typing.finalRank(report.evaluation),false);
}
// Boss mode result page: opens like the report book, waits for Enter (a name first when the time made the top ten), closes
// and returns to the boss select.
void BossFrame(World::Impl& world,ReportTask& report) {
    float turn=1;
    const bool enter=(world.pressed&0x80008u)!=0 || report.text.find('\r')!=std::string::npos;
    if (report.bossState==0) {
        if (report.age==0) world.TypingSound(0x000036A9u);
        turn=float(report.age)*.01666666753590107f;
        if (++report.age>=60) {
            report.bossState=1; report.age=0;
            if (report.bossRank>=0) { report.entry=1; report.name.clear(); report.text.clear(); }
        }
    } else if (report.bossState==1) {
        ++report.age;
        bool finish=false;
        if (report.entry==1) {
            NameEdit(report.name,report.text,3,[&] { world.TypingSound(0x000836A9u); },[&] { world.TypingSound(0x000936A9u); });
            finish=enter;
        } else finish=report.age>30 && (world.pressed&0xE000Eu)!=0;
        report.text.clear();
        if (finish) {
            if (report.bossRank>=0 && world.modes) {
                RankEntry& e=world.modes->tables[report.bossIndex+2][report.bossRank];
                std::memset(e.name,0,sizeof(e.name));
                std::memset(e.text,0,sizeof(e.text));
                std::memcpy(e.text,report.name.data(),std::min<size_t>(sizeof(e.text)-1,report.name.size()));
            }
            if (world.modes) world.modes->Store(world);
            report.entry=0; report.bossState=2; report.age=0;
            world.TypingSound(0x000336A9u);
        }
    } else {
        turn=2+float(report.age)*.01666666753590107f;
        if (++report.age>60) {
            world.typingResultsActive=false;
            // The select starts the players afresh like the first one did (state 0 -> init counts them in: players 1, lives from the options). A
            // player left in state 5 by the fight kept the count at 0 (SetGameMode / StartStage clear it), so the select's pad masks were indexed
            // with playersInGame -1 and no key moved the selection (reported on refbox after Strength A).
            for (auto& P:world.player) if (P.state==8||P.state==5) P.state=0;
            if (world.frontEnd) world.front.modeRequest=6;
            else world.SetGameMode(6);   // the boss select again
            return;
        }
    }
    Draw(world,report,turn);
}
}

bool TypingReportActive(World::Impl& world) { return Report(world)!=nullptr || CreditsRollActive(world); }
bool TypingReportNameActive(World::Impl& world) {
    if (world.typingChapterName.active) return true;  // the chapter ranking name (Original mode) is a text field too
    const auto* report=Report(world);
    return report && (report->entry==1 ||
        (report->scoreUi && report->scoreUi->phase==TypingScoreUi::Profile));
}
int TypingReportNameStage(World::Impl& world) {
    const auto& c=world.typingChapterName;
    if (c.active) return c.state==0 ? 1 : c.state==2 ? 2 : 3;   // state: 0 editing, 1 Yes, 2 No
    const auto* report=Report(world);
    if (report && report->entry==1) return report->nameState==0 ? 1 : report->nameState==2 ? 2 : 3;
    return 0;
}
bool QueueTypingReportText(World::Impl& world,std::string_view text) {
    if (CreditsRollActive(world)) return QueueCreditsRollText(world,text);
    auto* report=Report(world);
    if (!report) return false;
    if (report->scoreUi) return QueueTypingScoreUiText(*report->scoreUi,text);
    if (report->entry!=1) return false;
    report->text.append(text.substr(0,std::min<size_t>(32,text.size())));
    return true;
}

// Rankings page 4 (AC Players Result, Todus 0x004A19F0): rank, ordinal and name in the left page's header (entries 1..7 of
// 0x005E37AC), then, for a filled record, the same report page as at the end of a run.
void TypingRankingPlayersPage(World::Impl& world,const TypingFinalEvaluation& record,int rank,float alpha) {
    if (alpha<=0) return;
    auto cells=kRankHeaderCells;
    auto glyph=[&](int cell,const Piece& source) {
        std::copy(source.begin()+2,source.end(),cells[size_t(cell)].begin()+2);
    };
    std::array<bool,7> visible{};
    glyph(0,kRankHeaderGlyph[size_t(std::clamp(rank+1,0,9))]); visible[0]=true;
    glyph(1,kRankHeaderGlyph[size_t(rank<3 ? 10+rank : 13)]); visible[1]=true;
    std::vector<std::pair<char32_t,int>> atlasText;
    const auto name=NameCodepoints(std::string_view(record.name.data()));
    for (int i=0;i<5 && i<int(name.size());++i) {
        const char32_t c=name[size_t(i)];
        if (c>=128) { atlasText.push_back({c,2+i}); continue; }
        int index=-1;
        if (c>='A' && c<='Z') index=int(c-'A');
        else if (c>='a' && c<='z') index=int(c-'a')+26;
        else if (c!=' ') {
            constexpr std::string_view symbols="$.,?!\"@/#%0123456789'-()&*:";
            const auto at=symbols.find(char(c)); if (at!=std::string_view::npos) index=int(at)+52;
        }
        if (index<0) continue;
        glyph(2+i,kRankHeaderLetters[size_t(index)]); const int cell=2+i; visible[size_t(cell)]=true;
    }
    // the book driver (0x004978F0) draws the mode caption for every page: flag 2 = AC mode, flag 1 = DC mode
    constexpr Piece dcMode={0x27,0x50,0x3f440000,0x3b7ffbce,0x3f697ffa,0x3d07ffde,0x3e160419,0x3cf0068e,0x10000};
    constexpr Piece acMode={0x27,0x50,0x3f440000,0x3d200086,0x3f697ffa,0x3d8bffce,0x3e160419,0x3cf0068e,0x10000};
    Submit(world,record.originalMode ? dcMode : acMode,0,alpha);
    for (size_t i=0;i<cells.size();++i) if (visible[i]) Submit(world,cells[i],int(i)+1,alpha);
    for (const auto& [codepoint,cell]:atlasText)
        NameAtlasGlyph(world,codepoint,float(int32_t(cells[size_t(cell)][0])),float(int32_t(cells[size_t(cell)][1])),17.5f,
                       (uint32_t(std::clamp(alpha,0.f,1.f)*255.f+.5f)<<24)|0x00334455u,18.f);
    if (record.skillPoints>0) Contents(world,record,alpha,rank);
}

// Chapter ranking name entry (Todus 0x00491A30 -> 0x00497EE0): the same popup as the report's, five characters.
bool BeginTypingChapterName(World::Impl& world) {
    if (world.cfg.gameType!=0 || world.cfg.vsCpuOpponent>=0 || (world.typingPlayed[0] && world.typingPlayed[1]) || world.typing.chapterRankOfResult()<0) return false;  // 2P: the observed original run shows no popup
    world.typingChapterName={true,{},{},0};
    world.TypingSound(0x000036A9u);
    return true;
}
bool TypingChapterNameFrame(World::Impl& world) {
    auto& e=world.typingChapterName;
    if (!e.active) return true;
    const bool enter=(world.pressed&0x80008u)!=0 || e.text.find('\r')!=std::string::npos;
    const bool escape=e.text.find('\x1b')!=std::string::npos;
    bool done=false;
    if (e.state) {
        if (world.pressed&0x00500050u) { e.state=1; world.TypingSound(0x003E16A9u); }
        if (world.pressed&0x00A000A0u) { e.state=2; world.TypingSound(0x003E16A9u); }
        if (escape || (enter && e.state==2)) { e.state=0; world.TypingSound(0x000500A9u); }
        else if (enter) { world.typing.storeChapterRank(e.name); world.TypingSound(0x003016A9u); done=true; }
    } else {
        NameEdit(e.name,e.text,5,[&] { world.TypingSound(0x000836A9u); },[&] { world.TypingSound(0x000936A9u); });
        if (enter) { e.state=2; world.TypingSound(0x003E16A9u); }
    }
    e.text.clear();
    DrawName(world,e.name,e.state,world.typing.chapterRankOfResult(),true);
    if (done) e.active=false;
    return done;
}
bool QueueTypingChapterNameText(World::Impl& world,std::string_view text) {
    auto& e=world.typingChapterName;
    if (!e.active) return false;
    e.text.append(text.substr(0,std::min<size_t>(32,text.size())));
    return true;
}

void StartTypingReport(World::Impl& world,bool cleared) {
    const auto evaluation=world.typing.finalEvaluation(unsigned(std::max(0,int(world.civTotal))),
        unsigned(std::max(0,int(world.rescueTotal))),cleared);
    world.ts.Reset(); world.resQueue.clear();
    world.targets.clear(); world.targetCopy.clear();
    world.draws.clear(); world.hudSprites.clear();
    world.hud.menuText.clear(); world.hud.menuPanels.clear();
    world.typing.syncTargets({}); world.typingCharacters.clear();
    world.typingResultsActive=true;
    world.cfg.freePlay=false; world.cfg.credits=0;
    world.letterbox=world.letterboxCounter=0;
    world.projCenter[0]=320; world.projCenter[1]=240;
    world.SoundStopAll();
    auto* report=world.NewTask<ReportTask>(IdleReport,0x0047DFC0);
    report->evaluation=evaluation;
    report->cleared=cleared;
    if (world.typingPlayed[0] && world.typingPlayed[1]) {
        // 0x47DA69: both players' "played" bytes (0xA0FCEC / 0xA0FEF4) make the report kind 3
        report->two=true;
        report->evaluation=world.TypingController(0).finalEvaluation(unsigned(std::max(0,int(world.civTotal))),
            unsigned(std::max(0,int(world.rescueTotal))),cleared);
        report->evaluation.player=0;
        report->evaluation2=world.TypingController(1).finalEvaluation(unsigned(std::max(0,int(world.civTotal))),
            unsigned(std::max(0,int(world.rescueTotal))),cleared);
        report->evaluation2.player=1;
    }
    world.subState=10;
    TypingReportFrame(world); // Source47DFB0 enters the first presentation tick immediately.
}

void StartTypingBossResult(World::Impl& world) {
    ModesState& m=*world.modes;
    const int b=std::clamp(m.bossIndex,0,9);
    RankEntry* table=m.tables[b+2];
    // the time into the boss's table (0 = empty slot, a lower time ranks higher, equal times go behind)
    int rank=-1;
    for (int i=0;i<10;++i)
        if (table[i].score==0 || m.bossTime<table[i].score) { rank=i; break; }
    if (rank>=0) {
        for (int i=9;i>rank;--i) table[i]=table[i-1];
        table[rank]=RankEntry{};
        table[rank].score=m.bossTime;
        table[rank].b4=-1;
        std::memcpy(table[rank].name,"---",4);
        m.Store(world);
    }
    world.ts.Reset(); world.resQueue.clear();
    world.targets.clear(); world.targetCopy.clear();
    world.draws.clear(); world.hudSprites.clear();
    world.hud.menuText.clear(); world.hud.menuPanels.clear();
    world.typing.syncTargets({}); world.typingCharacters.clear();
    world.typingResultsActive=true;
    world.letterbox=world.letterboxCounter=0;
    world.projCenter[0]=320; world.projCenter[1]=240;
    world.SoundStopAll();
    // the finished arena's fog would black out the paper at depth 17 (as in the drill result book)
    world.env.ResetBlocks();
    world.env.InitInterp();
    auto* report=world.NewTask<ReportTask>(IdleReport,0x0047DFC0);
    report->boss=true;
    report->bossIndex=b;
    report->bossRank=rank;
    report->bossTime=m.bossTime;
    for (int i=0;i<10;++i) report->bossTimes[i]=table[i].score;
    world.subState=10;
    TypingReportFrame(world);
}

void TypingReportFrame(World::Impl& world) {
    auto* report=Report(world);
    if (!report) return;
    if (report->boss) { BossFrame(world,*report); return; }
    if (report->scoreUi) {
        TypingScoreUiFrame(world,*report->scoreUi);
        report->fn=report->scoreUi->phase==TypingScoreUi::Profile ? 0x004888F0 : 0x004A14C0;
        if (report->scoreUi->phase==TypingScoreUi::Done) {
            world.typingResultsActive=false;
            if (!report->cleared && world.gameMode==7) { world.StartTypingGameOver(); return; }  // Tod_e 0x47E2BE: push 7
            if (world.frontEnd) world.front.modeRequest=3;
            else world.SetGameMode(3);
        }
        return;
    }
    if (report->entry) {
        Draw(world,*report,1);
        if (report->entry==1) NameFrame(world,*report);
        else if (++report->entryFrames==3) report->entry=0;
        return;
    }
    float turn=1;
    if (report->wait>0) {
        --report->wait;
        if (world.pressed&0xE000Eu) report->wait=0;
        // 0x47E0B9: the name entry needs kind < 3 (not both agents); 0x47E1AD: kind 3 turns to the chapter spread first
        if (report->wait==0 && !report->two && world.cfg.gameType==0 && world.typing.finalRank(report->evaluation)>=0) {
            report->entry=1;
            report->name.clear(); report->text.clear(); report->nameState=0;
        }
    } else {
        if (report->age==0) world.TypingSound(report->phase==0 ? 0x000036A9u : 0x000236A9u);
        turn=float(report->phase)+float(report->age)*.01666666753590107f;
        if (report->two && report->phase==1) {
            turn=1;
            report->flip=float(report->age)*.01666666753590107f;
            if (report->age>=30) report->spread=1;            // 0x47E19B: the page index moves on at age 0x1E
        }
        if (++report->age>60) {
            // Tod_e FinalReportTask_Init 0x47E1B6: kind 3 with g_reportEndingCleared == 0 turns to the radar spread first. The flag stays 0 in Arcade, even after
            // the ending (original 2P run 2026-12-04: radar page, Enter, chapter page, Enter, game over), so two agents always flip
            if (report->phase==0) { report->phase=report->two ? 1 : 2; report->age=0; report->wait=36000; }
            else if (report->phase==1) { report->phase=2; report->age=0; report->wait=36000; report->flip=-1; }
            else if (report->two) {
                // two agents: no ranking registration, 0x47E2BE back to the game over / title like the one-player Done below
                world.TypingSound(0x000336A9u);
                world.typingResultsActive=false;
                if (!report->cleared && world.gameMode==7) { world.StartTypingGameOver(); return; }
                if (world.frontEnd) world.front.modeRequest=3;
                else world.SetGameMode(3);
                return;
            }
            else {
                world.TypingSound(0x000336A9u);
                report->scoreUi=std::make_unique<TypingScoreUi>();
                StartTypingScoreUi(world,*report->scoreUi,report->evaluation);
                report->fn=report->scoreUi->phase==TypingScoreUi::Profile ? 0x004888F0 : 0x004A14C0;
                return;
            }
        }
    }
    Draw(world,*report,turn);
}
}
