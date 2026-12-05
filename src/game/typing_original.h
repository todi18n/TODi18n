#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace game {

// English PC item identities. IDs1..16 are immediate pickups; only17..21
// enter the four function-key boxes (source454200/4ACF30).
enum class TypingOriginalItem : uint8_t {
    None = 0, GoldTranquilizer = 17, HandOfGod = 18,
    MolotovCocktail = 19, SulphuricAcid = 20, PainKiller = 21
};
inline std::string_view TypingOriginalItemName(TypingOriginalItem item) {
    switch (item) {
    case TypingOriginalItem::GoldTranquilizer: return "GOLD TRANQUILIZER";
    case TypingOriginalItem::HandOfGod: return "HAND OF GOD";
    case TypingOriginalItem::SulphuricAcid: return "SULPHURIC ACID";
    case TypingOriginalItem::MolotovCocktail: return "MOLOTOV COCKTAIL";
    case TypingOriginalItem::PainKiller: return "PAIN KILLER";
    default: return "EMPTY";
    }
}

// Item id 16 in a komono / enemy record is not an item: it asks for a random one (Todus.exe 0x004674F0, called from the
// constructors at 0x00455264 / 0x00456274 with the record's rot[0] as the group number). The stage's table
// (0x005B6D14[stage]) maps the group to three item ids, one of which is drawn by the lowest rank of the players in game
// (0x00A12746, capped at 5) with the weights 0x005B6D29 + 3 * rank (rank 0 uses rank 1's row). Items outside 1..20 become 1.
inline constexpr int kTypingOriginalRandomItem = 16;
inline int TypingOriginalRollItem(int stage, int group, int rank, int roll) {
    // Todus.exe 0x005B6C70: the four-byte item groups the per-stage tables point into (fourth byte is padding).
    static constexpr uint8_t groups[21][3] = {
        {1,9,4}, {8,5,5}, {9,8,14}, {3,3,4}, {8,5,5}, {1,1,3}, {8,8,10}, {3,4,3}, {3,3,4}, {8,3,3}, {6,6,10},
        {1,15,15}, {3,11,11}, {1,4,4}, {1,8,8}, {8,8,7}, {3,10,3}, {8,6,11}, {15,15,14}, {1,6,6}, {9,1,1}};
    static constexpr int firstGroup[6] = {1, 3, 13, 17, 19, 20};  // where each stage's table starts in `groups`
    static constexpr uint8_t weights[6][3] = {{70,20,10}, {70,20,10}, {50,30,20}, {30,40,30}, {20,30,50}, {10,20,70}};
    if (stage<0 || stage>5 || group<0) return 1;
    const int index = firstGroup[stage] + group;
    if (index >= 21) return 1;
    const auto& row = weights[std::clamp(rank, 0, 5)];
    int chosen = 2, sum = 0;
    for (int i=0;i<3;++i) { sum += row[i]; if (roll % 100 < sum) { chosen = i; break; } }
    const int item = groups[index][chosen];
    return item>0 && item<21 ? item : 1;
}

struct TypingOriginalProgress {
    std::array<uint8_t,6> chapterCoins{};
    unsigned coins() const {
        unsigned result = 0;
        for (uint8_t mask : chapterCoins) result += std::popcount(unsigned(mask & 31));
        return result;
    }
    // Source49F800 awards one cumulative unlock at each five-coin boundary.
    uint8_t unlocks() const {
        constexpr uint8_t flags[] = {1,8,2,32,4,16};
        uint8_t result = 0;
        for (unsigned tier=0;tier<std::min(6u,coins()/5);++tier) result |= flags[tier];
        return result;
    }
};

// Source49FD40/5E4808..4821: chapter-specific achievement requirements.
inline uint8_t TypingOriginalChapterCoins(int chapter, uint64_t points,
    unsigned accuracy, unsigned rankAs, bool usedContinue) {
    constexpr unsigned scores[] = {3000,4000,3500,3500,4000,4000};
    constexpr unsigned accuracies[] = {80,85,90,90,93,95};
    constexpr unsigned ranks[] = {20,30,30,30,30,30};
    if (chapter<1 || chapter>6) return 0;
    const unsigned index=unsigned(chapter-1);
    return uint8_t(1u | (points>=scores[index]?2u:0u) |
        (accuracy>=accuracies[index]?4u:0u) | (rankAs>=ranks[index]?8u:0u) |
        (!usedContinue?16u:0u));
}

// Todus.exe 0x00A39E40 (TypingItemFlags): item effects that outlive the pickup. Bits 0 and 3 and 4 are cleared by the
// scene counter (Source40B120, `and [0xA39E40], 0xE6`), so the others survive scenes and chapters.
namespace TypingItemFlag {
constexpr uint32_t MeatHeads       = 0x02;  // Balloon Head Meat: enlarged heads
constexpr uint32_t GenreDictionary = 0x04;
constexpr uint32_t AlienDictionary = 0x08;
constexpr uint32_t Item12          = 0x10;  // item 12 (effect not decoded)
constexpr uint32_t Hamburger       = 0x20;  // muted weapon sound
constexpr uint32_t CostumeA        = 0x40;  // item 14: the costume kinds below
constexpr uint32_t CostumeB        = 0x80;  // item 15
constexpr uint32_t Costumes        = CostumeA | CostumeB;
constexpr uint32_t KeptBySceneClear = MeatHeads | GenreDictionary | Hamburger | Costumes;   // 0xE6
}

// Item ids of the pickups that only set a flag (the stocked items 17..21 are TypingOriginalItem).
namespace TypingItemId {
constexpr int Meat = 5, GenreDictionary = 6, AlienDictionary = 11, Item12 = 12, Hamburger = 13, CostumeA = 14, CostumeB = 15;
}

// Character kinds the costume items replace (Todus.exe character setup 0x004742D0 handles kinds 0x1E..0x38).
namespace TypingCostumeKind {
constexpr int SwappableA = 0x39, SwappableB = 0x3A;      // kinds that costume items replace
constexpr int CostumeAForA = 7, CostumeAForB = 8;        // TypingItemFlag::CostumeA
constexpr int CostumeBForA = 0x34, CostumeBForB = 0x21;  // TypingItemFlag::CostumeB
}

inline int TypingOriginalCharacterKind(uint32_t flags,int kind) {
    using namespace TypingCostumeKind;
    if (kind!=SwappableA && kind!=SwappableB) return kind;
    if (flags&TypingItemFlag::CostumeA) return kind==SwappableA?CostumeAForA:CostumeAForB;
    if (flags&TypingItemFlag::CostumeB) return kind==SwappableA?CostumeBForA:CostumeBForB;
    return kind;
}

// Meat (Balloon Head Meat) draw scales, from the original's node callbacks: node 2 is the head.
namespace TypingMeatScale {
constexpr int HeadNode = 2;
constexpr int SmallerHeadKind = 14;                              // Todus.exe 0x442BF0 / 0x4375E8: kind 0xE gets 1.8 instead of 2.0
constexpr std::array<float,3> Head          {2.0f,2.0f,2.0f};    // zombies and player bodies (0x4390E0, 0x442BF0, 0x47AF87)
constexpr std::array<float,3> HeadSmallerKind {1.8f,1.8f,1.0f};  // kind 14 (0x442BF0)
constexpr std::array<float,3> CivilianHead  {1.5f,1.0f,1.5f};    // civilians (0x476400 / 0x4764C0 / 0x482FED)
constexpr std::array<float,3> None          {1.0f,1.0f,1.0f};
}

inline std::array<float,3> TypingOriginalNodeScale(uint32_t flags,int kind,bool civilian,int node) {
    using namespace TypingMeatScale;
    if (!(flags&TypingItemFlag::MeatHeads) || node!=HeadNode) return None;
    // Civilians only get the head scale; their hands and feet (nodes 5, 8, 12, 15) are drawn plain by the character node
    // callback (0x47B1C5 case). The old doubling of those nodes came from the HOTD2 civilian item.
    if (civilian) return CivilianHead;
    return kind==SmallerHeadKind?HeadSmallerKind:Head;
}

class TypingOriginalState {
public:
    void reset(uint8_t unlocks=0) {
        slots_={}; handFrames_=painFrames_=0; frameRemainder_=0; usedContinue_=false; newlyEarned_=0;
        sourceFlags_=temporaryScenes_=0;
        unlimitedHand_=(unlocks&16)!=0;
        // Source4834F7: ten coins begin with two Molotovs; thirty coins
        // reserve the first slot for the repeatedly restored Hand of God.
        if (unlocks&8) {
            slots_[1]=TypingOriginalItem::MolotovCocktail;
            slots_[(unlocks&16)?2:0]=TypingOriginalItem::MolotovCocktail;
        }
        replenishHand();
    }
    void beginChapter() { usedContinue_=false; newlyEarned_=0; }
    void noteContinue() { usedContinue_=true; }
    bool usedContinue() const { return usedContinue_; }
    bool collect(int item) {
        if (item<17 || item>21) return false;
        const auto value=static_cast<TypingOriginalItem>(item);
        const auto free=std::find(slots_.begin(),slots_.end(),TypingOriginalItem::None);
        if (free!=slots_.end()) *free=value;
        else { std::move(slots_.begin()+1,slots_.end(),slots_.begin());slots_.back()=value; }
        return true;
    }
    bool immediate(int item) {
        switch (item) {
        using namespace TypingItemFlag;
        case TypingItemId::Meat: sourceFlags_|=MeatHeads;break;                       // enlarged heads
        case TypingItemId::GenreDictionary: sourceFlags_|=GenreDictionary;break;
        case TypingItemId::AlienDictionary: sourceFlags_|=AlienDictionary;temporaryScenes_+=2;break;
        case TypingItemId::Item12: sourceFlags_|=Item12;break;
        case TypingItemId::Hamburger: sourceFlags_|=Hamburger;break;                  // muted weapon sound
        case TypingItemId::CostumeA: sourceFlags_=(sourceFlags_&~CostumeB)|CostumeA;break;
        case TypingItemId::CostumeB: sourceFlags_=(sourceFlags_&~CostumeA)|CostumeB;break;
        default: return false;
        }
        return true;
    }
    uint32_t sourceFlags() const { return sourceFlags_; }
    void clearSourceFlags(uint32_t mask) { sourceFlags_&=~mask; }
    bool genreDictionary() const { return (sourceFlags_&TypingItemFlag::GenreDictionary)!=0; }
    bool alienDictionary() const { return (sourceFlags_&TypingItemFlag::AlienDictionary)!=0; }
    void finishGenreDictionary() { sourceFlags_&=~TypingItemFlag::GenreDictionary; }
    void noteRankEffect() { temporaryScenes_+=2; }
    void sceneClear() {
        // Source40B120 restores transient item flags when its shared scene
        // counter expires; permanent presentation flags and genre survive.
        if (temporaryScenes_ && --temporaryScenes_==0) sourceFlags_&=TypingItemFlag::KeptBySceneClear;
    }
    TypingOriginalItem use(unsigned slot,bool hasTarget) {
        if (slot>=slots_.size() || handFrames_ || painFrames_) return TypingOriginalItem::None;
        const auto item=slots_[slot];
        if ((item==TypingOriginalItem::SulphuricAcid || item==TypingOriginalItem::MolotovCocktail) && !hasTarget)
            return TypingOriginalItem::None;
        if (item==TypingOriginalItem::HandOfGod) handFrames_=900;
        if (item==TypingOriginalItem::PainKiller) painFrames_=900;
        if (item==TypingOriginalItem::GoldTranquilizer) noteRankEffect();
        slots_[slot]=TypingOriginalItem::None;
        return item;
    }
    void updateFrames(unsigned frames) {
        handFrames_-=std::min(handFrames_,frames);
        painFrames_-=std::min(painFrames_,frames);
        replenishHand();
    }
    void updateSeconds(double seconds) {
        if (!std::isfinite(seconds) || seconds<=0) return;
        frameRemainder_+=std::min(seconds,60.0)*60.0;
        const unsigned frames=unsigned(frameRemainder_+1e-8);
        frameRemainder_-=frames;
        updateFrames(frames);
    }
    bool anyKeyCorrect() const { return handFrames_!=0; }
    bool invulnerable() const { return painFrames_!=0; }
    unsigned remainingFrames() const { return std::max(handFrames_,painFrames_); }
    const auto& slots() const { return slots_; }
    uint8_t newlyEarnedCoins() const { return newlyEarned_; }
    void setNewlyEarnedCoins(uint8_t mask) { newlyEarned_=mask; }
private:
    std::array<TypingOriginalItem,4> slots_{};
    unsigned handFrames_=0,painFrames_=0;
    double frameRemainder_=0;
    bool usedContinue_=false,unlimitedHand_=false;
    uint8_t newlyEarned_=0;
    uint32_t sourceFlags_=0;
    unsigned temporaryScenes_=0;
    void replenishHand() {
        if (unlimitedHand_ && !handFrames_ && !painFrames_) slots_[0]=TypingOriginalItem::HandOfGod;
    }
};
} // namespace game
