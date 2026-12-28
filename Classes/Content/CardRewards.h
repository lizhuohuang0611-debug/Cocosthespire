/***************************************************************************
  文件名称：CardRewards.h
  功    能：声明用于筛选奖励、商店、变牌及战斗内生成的候选牌的接口和数据类型。
  调用关系：AdventureContent、AdventureRewards、EventCatalog 引用本文件的声明，
            主要使用 CardCatalog 中的声明。
  说    明：具体实现位于 CardRewards.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_

#include <array>
#include <cstddef>

#include "Content/CardCatalog.h"

namespace cts::content {

// 候选按完整设计目录计算，不按当前可执行子集重分配概率。
/***************************************************************************
  函数名称：RewardCards
  功    能：取得奖励卡牌。
  输入参数：pool：可选条目的候选池；multiplayer：是否为联机模式；rarity：稀有度，
            默认为 std::nullopt；excludeName：exclude名称，默认为 {}。
  返 回 值：牌组条目列表。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::vector<battle::DeckEntry> RewardCards(
    CardPool pool, bool multiplayer,
    std::optional<Rarity> rarity = std::nullopt,
    std::string_view excludeName = {});

// 按设计池原序，仅保留指定稀有度且最终形态可执行的奖励牌。
/***************************************************************************
  函数名称：PlayableRewardCards
  功    能：可执行奖励卡牌。
  输入参数：pool：可选条目的候选池；multiplayer：是否为联机模式；rarity：稀有度；
            upgraded：是否使用升级形态。
  返 回 值：牌组条目列表。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::vector<battle::DeckEntry> PlayableRewardCards(CardPool pool,
                                                   bool multiplayer,
                                                   Rarity rarity,
                                                   bool upgraded);

// 角色牌（含基础）只变为本角色奖励牌，无色、状态、诅咒各自同类变化。
// 不返回原牌、战斗衍生牌或跨池替代品，候选均未升级。
/***************************************************************************
  函数名称：TransformCandidates
  功    能：计算牌组条目列表中的变换候选。
  输入参数：original：变换前的原始条目；multiplayer：是否为联机模式。
  返 回 值：牌组条目列表。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::vector<battle::DeckEntry> TransformCandidates(
    battle::CardDefinitionId original, bool multiplayer);

// 发现为展示三选一；其余来源直接决定生成内容。只给出定义，不执行入手或改费。
/***************************************************************************
  类型名称：Generation
  功    能：区分生成的取值。
  说    明：取值包括 Discovery、RandomColorless、Magnetism、RandomAttack、Jackpot。
 ***************************************************************************/
enum class Generation {
  Discovery,
  RandomColorless,
  Magnetism,
  RandomAttack,
  Jackpot
};
/***************************************************************************
  函数名称：GenerateCardChoices
  功    能：生成牌选择。
  输入参数：source：操作来源；character：角色定义编号；multiplayer：是否为联机模式；
            upgraded：是否使用升级形态；random：用于候选抽取的随机源。
  返 回 值：牌组条目列表，未取得结果时为空。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::optional<std::vector<battle::DeckEntry>> GenerateCardChoices(
    Generation source, CardPool character, bool multiplayer, bool upgraded,
    battle::DecisionRandom& random);

// 组内按定义等概率无放回抽取，重复定义仅保留首个副本，跨组可重复。
// 不同定义不足时不消耗随机数；随机下标非法时拒绝整组。
/***************************************************************************
  函数名称：SampleDistinct
  功    能：取得采样互异。
  输入参数：pool：可选条目的候选池；count：本次处理的数量；random：用于候选抽取的随机源。
  返 回 值：牌组条目列表，未取得结果时为空。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::optional<std::vector<battle::DeckEntry>> SampleDistinct(
    std::vector<battle::DeckEntry> pool, std::size_t count,
    battle::DecisionRandom& random);

/***************************************************************************
  类型名称：ShopCard
  功    能：描述商店中的一张候选牌。
  说    明：价格对应当前提供的牌面，供商品上架时使用。
 ***************************************************************************/
struct ShopCard {
  battle::DeckEntry card;
  int price;
};

// 常规地图 1～3、最终地图 4；每店每人生成一次，重开时由商店复用结果。
/***************************************************************************
  函数名称：ColorlessShop
  功    能：取得无色牌商店。
  输入参数：stage：当前章节；random：用于候选抽取的随机源。
  返 回 值：array商店牌2，未取得结果时为空。
  说    明：用于游戏内容中的筛选奖励、商店、变牌及战斗内生成的候选牌。
 ***************************************************************************/
std::optional<std::array<ShopCard, 2>> ColorlessShop(
    int stage, battle::DecisionRandom& random);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDREWARDS_H_
