#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDS_ADVANCEDCARDS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDS_ADVANCEDCARDS_H_

#include "Content/CardCatalog.h"

namespace cts::content::cards {

std::vector<battle::CardGenerationEntry> ColorlessCandidates(
    battle::ColorlessPool pool, battle::CharacterDefinitionId character,
    bool multiplayer, battle::CardDefinitionId original);
// 第二阶段仅填充已核对的目录项，不建立同名副本，不在目录初始化时反查自身。
void RegisterAdvanced(std::vector<CardInfo>& entries);
void RegisterAutoCards(std::vector<CardInfo>& entries);
void RegisterDefenseCards(std::vector<CardInfo>& entries);
void RegisterScalingCards(std::vector<CardInfo>& entries);
void RegisterPileCards(std::vector<CardInfo>& entries);
void FinalizePileCards(std::vector<CardInfo>& entries);
void RegisterReactionCards(std::vector<CardInfo>& entries);
std::string DescribeAutoCards(battle::CardDefinitionId id, bool upgraded);
std::string DescribeDefenseCards(battle::CardDefinitionId id, bool upgraded);
std::string DescribeScalingCards(battle::CardDefinitionId id, bool upgraded);
std::string DescribePileCards(battle::CardDefinitionId id, bool upgraded);
std::string DescribeReactionCards(battle::CardDefinitionId id, bool upgraded);
std::string AutoCardsChoice(battle::CardDefinitionId id, bool upgraded,
                            std::size_t index);
std::string PileCardsChoice(battle::CardDefinitionId id, bool upgraded,
                            std::size_t index);
std::string DescribeAdvanced(battle::CardDefinitionId id, bool upgraded);
std::string AdvancedChoice(battle::CardDefinitionId id, bool upgraded,
                           std::size_t index);
}  // namespace cts::content::cards
#endif
