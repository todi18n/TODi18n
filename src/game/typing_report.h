#pragma once
#include "game/world.h"
#include "game/typing_profile.h"
#include <string_view>

namespace game {
void StartTypingReport(World::Impl& world, bool cleared);
void StartTypingBossResult(World::Impl& world);
void TypingReportFrame(World::Impl& world);
bool TypingReportActive(World::Impl& world);
bool TypingReportNameActive(World::Impl& world);
int TypingReportNameStage(World::Impl& world);   // 0 no name dialog, 1 editing, 2 "Is this name OK?" on No, 3 on Yes (chapter ranking and report; the boss entry has no dialog)
void TypingRankingPlayersPage(World::Impl& world,const TypingFinalEvaluation& record,int rank,float alpha);
bool BeginTypingChapterName(World::Impl& world);   // true when the finished chapter made its top ten (name entry opened)
bool TypingChapterNameFrame(World::Impl& world);   // true once the name is confirmed
bool QueueTypingChapterNameText(World::Impl& world,std::string_view text);
bool QueueTypingReportText(World::Impl& world,std::string_view text);
}
