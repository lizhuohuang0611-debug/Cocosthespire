#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_

#include <array>
#include <cstddef>

#include "Content/CardCatalog.h"

namespace cts::content {

// 候选按完整设计目录计算，不按当前可执行子集重分配概率。
std::vector<battle::DeckEntry> RewardCards(
    CardPool pool, bool multiplayer,
    std::optional<Rarity> rarity = std::nullopt,
    std::string_view excludeName = {});

// 按设计池原序，仅保留指定稀有度且最终形态可执行的奖励牌。
std::vector<battle::DeckEntry> PlayableRewardCards(CardPool pool,
                                                   bool multiplayer,
                                                   Rarity rarity,
                                                   bool upgraded);

// 角色牌（含基础）只变为本角色奖励牌，无色、状态、诅咒各自同类变化。
// 不返回原牌、战斗衍生牌或跨池替代品，候选均未升级。
std::vector<battle::DeckEntry> TransformCandidates(
    battle::CardDefinitionId original, bool multiplayer);

// 发现为展示三选一；其余来源直接决定生成内容。只给出定义，不执行入手或改费。
enum class Generation {
  Discovery,
  RandomColorless,
  Magnetism,
  RandomAttack,
  Jackpot
};
std::optional<std::vector<battle::DeckEntry>> GenerateCardChoices(
    Generation source, CardPool character, bool multiplayer, bool upgraded,
    battle::DecisionRandom& random);

// 组内按定义等概率无放回抽取，重复定义仅保留首个副本，跨组可重复。
// 不同定义不足时不消耗随机数；随机下标非法时拒绝整组。
std::optional<std::vector<battle::DeckEntry>> SampleDistinct(
    std::vector<battle::DeckEntry> pool, std::size_t count,
    battle::DecisionRandom& random);

struct ShopCard {
  battle::DeckEntry card;
  int price;
};

// 常规地图 1～3、最终地图 4；每店每人生成一次，重开时由商店复用结果。
std::optional<std::array<ShopCard, 2>> ColorlessShop(
    int stage, battle::DecisionRandom& random);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_
